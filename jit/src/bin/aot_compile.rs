//! Clean-room parallel ARM64 AOT cross-compiler for Fields of Mistria (3 ELF64 modules).
//!
//! Maps `FieldsOfMistria`, `libfmod.so.14`, and `libfmodstudio.so.14` at their exact runtime
//! virtual addresses matching `runtime/src/elf_loader.c`, compiles all `.eh_frame` FDE functions
//! into optimized `aarch64-linux-android` relocatable machine code
//! (`fomjit-v1-aarch64-<sha16>.bin`), and pairs seamlessly with the embedded Cranelift Lazy-JIT
//! fallback for any unharvested targets.

use fomjit::cache::{write_aot_bundle, CACHE_VERSION};
use fomjit::decoder::{decode_function, MappedPe};
use fomjit::lower::{aarch64_android_isa, compile_function_for_isa, CompiledCode};
use fomjit::sha256::sha256_hex_prefix;
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Mutex;
use std::time::Instant;

const MODS: &[(&str, u64)] = &[
    ("FieldsOfMistria", 0x0002_0000_0000),
    ("libfmod.so.14", 0x0002_0200_0000),
    ("libfmodstudio.so.14", 0x0002_0300_0000),
];

fn rd16(b: &[u8], off: usize) -> u16 {
    u16::from_le_bytes(b[off..off + 2].try_into().unwrap())
}
fn rd32(b: &[u8], off: usize) -> u32 {
    u32::from_le_bytes(b[off..off + 4].try_into().unwrap())
}
fn rd64(b: &[u8], off: usize) -> u64 {
    u64::from_le_bytes(b[off..off + 8].try_into().unwrap())
}

struct LoadedElf {
    name: &'static str,
    base: u64,
    code_lo: u64,
    code_hi: u64,
    image: Vec<u8>,
    ranges: Vec<(u64, u64)>,
}

fn cstr_at(buf: &[u8], off: usize) -> &str {
    if off >= buf.len() {
        return "";
    }
    let slice = &buf[off..];
    let end = slice.iter().position(|&b| b == 0).unwrap_or(slice.len());
    std::str::from_utf8(&slice[..end]).unwrap_or("")
}

fn load_elf_module(path: &Path, name: &'static str, fixed_bias: u64) -> Result<LoadedElf, String> {
    let raw = std::fs::read(path)
        .map_err(|e| format!("failed to read {}: {e}", path.display()))?;
    if raw.len() < 64 || &raw[0..4] != b"\x7fELF" || raw[4] != 2 || rd16(&raw, 18) != 62 {
        return Err(format!("{} is not an x86-64 ELF64 binary", path.display()));
    }
    let e_type = rd16(&raw, 16);
    let bias = if e_type == 3 /* ET_DYN */ { fixed_bias } else { 0 };
    let e_phoff = rd64(&raw, 32) as usize;
    let e_shoff = rd64(&raw, 40) as usize;
    let e_phentsize = rd16(&raw, 54) as usize;
    let e_phnum = rd16(&raw, 56) as usize;
    let e_shentsize = rd16(&raw, 58) as usize;
    let e_shnum = rd16(&raw, 60) as usize;
    let e_shstrndx = rd16(&raw, 62) as usize;

    let mut vmin = u64::MAX;
    let mut vmax = 0u64;
    for i in 0..e_phnum {
        let po = e_phoff + i * e_phentsize;
        if po + 56 > raw.len() {
            break;
        }
        if rd32(&raw, po) == 1 {
            let p_vaddr = rd64(&raw, po + 16);
            let p_memsz = rd64(&raw, po + 40);
            let lo = (bias + p_vaddr) & !0xFFF;
            let hi = (bias + p_vaddr + p_memsz + 0xFFF) & !0xFFF;
            vmin = vmin.min(lo);
            vmax = vmax.max(hi);
        }
    }
    if vmin >= vmax {
        return Err(format!("no PT_LOAD segments in {}", path.display()));
    }
    let img_sz = (vmax - vmin) as usize;
    let mut image = vec![0u8; img_sz];
    for i in 0..e_phnum {
        let po = e_phoff + i * e_phentsize;
        if po + 56 > raw.len() {
            break;
        }
        if rd32(&raw, po) == 1 {
            let p_offset = rd64(&raw, po + 8) as usize;
            let p_vaddr = rd64(&raw, po + 16);
            let p_filesz = rd64(&raw, po + 32) as usize;
            let dst = (bias + p_vaddr - vmin) as usize;
            if p_filesz > 0 && p_offset + p_filesz <= raw.len() && dst + p_filesz <= img_sz {
                image[dst..dst + p_filesz].copy_from_slice(&raw[p_offset..p_offset + p_filesz]);
            }
        }
    }

    let shstr_hdr = e_shoff + e_shstrndx * e_shentsize;
    let shstr_off = rd64(&raw, shstr_hdr + 24) as usize;
    let shstr_sz = rd64(&raw, shstr_hdr + 32) as usize;
    let shstr = &raw[shstr_off..(shstr_off + shstr_sz).min(raw.len())];

    let mut text_sec: Option<(u64, u64)> = None;
    let mut fini_sec: Option<(u64, u64)> = None;
    let mut eh_sec: Option<(usize, usize, u64)> = None;
    for i in 0..e_shnum {
        let so = e_shoff + i * e_shentsize;
        if so + 64 > raw.len() {
            break;
        }
        let nm = cstr_at(shstr, rd32(&raw, so) as usize);
        let sh_addr = rd64(&raw, so + 16);
        let sh_offset = rd64(&raw, so + 24) as usize;
        let sh_size = rd64(&raw, so + 32);
        match nm {
            ".text" => text_sec = Some((sh_addr, sh_size)),
            ".fini" => fini_sec = Some((sh_addr, sh_size)),
            ".eh_frame" => eh_sec = Some((sh_offset, sh_size as usize, bias + sh_addr)),
            _ => {}
        }
    }
    let (t_addr, t_sz) = text_sec.ok_or_else(|| format!("missing .text in {name}"))?;
    let code_lo = bias + t_addr;
    let text_hi = bias + t_addr + t_sz;
    let code_hi = match fini_sec {
        Some((fa, fs)) => text_hi.max(bias + fa + fs),
        None => text_hi,
    };

    let mut ranges = Vec::new();
    if let Some((eh_off, eh_sz, eh_va)) = eh_sec {
        if eh_off + eh_sz <= raw.len() && eh_sz >= 16 {
            let ef = &raw[eh_off..eh_off + eh_sz];
            let mut pos = 0usize;
            while pos + 4 <= eh_sz {
                let len32 = rd32(ef, pos);
                if len32 == 0 {
                    break;
                }
                let (hdr_sz, rec_len) = if len32 == 0xffff_ffff {
                    if pos + 12 > eh_sz {
                        break;
                    }
                    (12usize, rd64(ef, pos + 4) as usize)
                } else {
                    (4usize, len32 as usize)
                };
                let next = pos.saturating_add(hdr_sz).saturating_add(rec_len);
                if next > eh_sz || pos + hdr_sz + 4 > eh_sz {
                    break;
                }
                let cie_id = rd32(ef, pos + hdr_sz);
                if cie_id != 0 {
                    let fde_pc = pos + hdr_sz + 4;
                    if fde_pc + 8 <= next {
                        let pc_rel = i32::from_le_bytes(ef[fde_pc..fde_pc + 4].try_into().unwrap()) as i64;
                        let pc_rng = rd32(ef, fde_pc + 4) as u64;
                        let lo = (eh_va + fde_pc as u64).wrapping_add(pc_rel as u64);
                        let hi = lo.wrapping_add(pc_rng);
                        if pc_rng > 0 && lo >= code_lo && hi <= code_hi {
                            ranges.push((lo, hi));
                        }
                    }
                }
                pos = next;
            }
        }
    }
    ranges.sort_unstable_by_key(|&(lo, _)| lo);
    ranges.dedup_by_key(|r| r.0);

    Ok(LoadedElf {
        name,
        base: vmin,
        code_lo,
        code_hi,
        image,
        ranges,
    })
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() < 3 {
        eprintln!(
            "Usage: {} <FieldsOfMistria_Linux_dir> <out_dir> [--jobs N] [--limit N]",
            args[0]
        );
        std::process::exit(2);
    }
    let game_dir = PathBuf::from(&args[1]);
    let out_dir = PathBuf::from(&args[2]);

    let mut jobs = std::thread::available_parallelism()
        .map(|n| n.get())
        .unwrap_or(4);
    let mut limit: Option<usize> = None;
    let mut i = 3;
    while i < args.len() {
        match args[i].as_str() {
            "--jobs" if i + 1 < args.len() => {
                jobs = args[i + 1].parse().unwrap_or(jobs).max(1);
                i += 2;
            }
            "--limit" if i + 1 < args.len() => {
                limit = args[i + 1].parse().ok();
                i += 2;
            }
            other => {
                eprintln!("Unknown argument: {other}");
                std::process::exit(2);
            }
        }
    }

    let t0 = Instant::now();
    let mut loaded_mods = Vec::with_capacity(MODS.len());
    for &(fname, bias) in MODS {
        let m = load_elf_module(&game_dir.join(fname), fname, bias).unwrap_or_else(|e| {
            eprintln!("[fom-aot] ERROR: {e}");
            std::process::exit(1);
        });
        eprintln!(
            "[fom-aot] mapped {:<20} base=0x{:x} code=0x{:x}..0x{:x} funcs={}",
            m.name,
            m.base,
            m.code_lo,
            m.code_hi,
            m.ranges.len()
        );
        loaded_mods.push(m);
    }

    // Match runtime ol_jit_init_elf(): hash FieldsOfMistria's executable .text range.
    let m0 = &loaded_mods[0];
    let hash_off = (m0.code_lo.saturating_sub(m0.base) as usize).min(m0.image.len());
    let hash_len = ((m0.code_hi - m0.code_lo) as usize).min(m0.image.len().saturating_sub(hash_off));
    let pe_sha16 = sha256_hex_prefix(&m0.image[hash_off..hash_off + hash_len], 8);

    let mapped_pes: Vec<MappedPe> = loaded_mods
        .iter()
        .map(|m| unsafe {
            MappedPe::from_elf_memory(
                m.base,
                m.image.as_ptr(),
                m.image.len(),
                m.code_lo,
                m.code_hi,
                &m.ranges,
            )
        })
        .collect();

    let mut targets: Vec<(usize, u64)> = Vec::new();
    for (mi, pe) in mapped_pes.iter().enumerate() {
        for &(lo, _) in &pe.pdata {
            targets.push((mi, lo));
        }
    }
    if let Some(lim) = limit {
        targets.truncate(lim);
    }

    let total = targets.len();
    eprintln!(
        "[fom-aot] FieldsOfMistria sha16={pe_sha16} hash_len={hash_len} total_funcs={total} jobs={jobs}"
    );

    let isa = aarch64_android_isa();
    let next_idx = AtomicUsize::new(0);
    let ok_count = AtomicUsize::new(0);
    let skip_count = AtomicUsize::new(0);
    let results: Mutex<Vec<(u64, u32, CompiledCode)>> = Mutex::new(Vec::with_capacity(total));
    let skip_reasons: Mutex<BTreeMap<String, usize>> = Mutex::new(BTreeMap::new());

    std::thread::scope(|s| {
        for _ in 0..jobs {
            s.spawn(|| {
                let mut local: Vec<(u64, u32, CompiledCode)> = Vec::with_capacity(1024);
                let mut local_reasons: BTreeMap<String, usize> = BTreeMap::new();
                loop {
                    let start = next_idx.fetch_add(64, Ordering::Relaxed);
                    if start >= total {
                        break;
                    }
                    let end = (start + 64).min(total);
                    for &(mi, va) in &targets[start..end] {
                        let pe = &mapped_pes[mi];
                        let Ok(decoded) = decode_function(pe, va, 0) else {
                            skip_count.fetch_add(1, Ordering::Relaxed);
                            *local_reasons.entry("decode_err".to_string()).or_default() += 1;
                            continue;
                        };
                        match compile_function_for_isa(&decoded, 0, true, isa) {
                            Ok(code) => {
                                local.push((va, 0, code));
                                let done = ok_count.fetch_add(1, Ordering::Relaxed) + 1;
                                if done % 5_000 == 0 {
                                    eprintln!(
                                        "[fom-aot] progress: {done}/{total} ({:.1}%) in {:.1}s",
                                        (done as f64) * 100.0 / (total as f64),
                                        t0.elapsed().as_secs_f64()
                                    );
                                }
                            }
                            Err(e) => {
                                skip_count.fetch_add(1, Ordering::Relaxed);
                                let key = e.split(" at 0x").next().unwrap_or(&e).to_string();
                                *local_reasons.entry(key).or_default() += 1;
                            }
                        }
                    }
                    if local.len() >= 2048 {
                        results.lock().unwrap().append(&mut local);
                    }
                }
                if !local.is_empty() {
                    results.lock().unwrap().append(&mut local);
                }
                let mut gr = skip_reasons.lock().unwrap();
                for (k, v) in local_reasons {
                    *gr.entry(k).or_default() += v;
                }
            });
        }
    });

    let mut compiled = results.into_inner().unwrap();
    compiled.sort_unstable_by_key(|r| r.0);

    let reasons = skip_reasons.into_inner().unwrap();
    if !reasons.is_empty() {
        eprintln!("[fom-aot] skip reasons breakdown:");
        let mut sorted: Vec<_> = reasons.into_iter().collect();
        sorted.sort_by(|a, b| b.1.cmp(&a.1));
        for (k, v) in sorted.iter().take(25) {
            eprintln!("  {v:5}x  {k}");
        }
    }

    std::fs::create_dir_all(&out_dir).ok();
    let out_file = out_dir.join(format!("fomjit-v{CACHE_VERSION}-aarch64-{pe_sha16}.bin"));
    let bytes = write_aot_bundle(&out_file, hash_len as u64, &compiled).unwrap_or_else(|e| {
        eprintln!("[fom-aot] ERROR writing {}: {e}", out_file.display());
        std::process::exit(1);
    });

    eprintln!(
        "[fom-aot] DONE: compiled={} skipped={} (Lazy-JIT fallback) size={:.2} MiB time={:.1}s -> {}",
        compiled.len(),
        skip_count.load(Ordering::Relaxed),
        (bytes as f64) / (1024.0 * 1024.0),
        t0.elapsed().as_secs_f64(),
        out_file.display()
    );
}
