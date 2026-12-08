# Fields of Mistria — Android Compatibility Port (`arm64-v8a`)

**[Deutsch (README.de.md)](README.de.md)**

A clean-room Android (`arm64-v8a`, Android 10+ / API 29+) compatibility layer and dynamic recompiler for the **Linux x86-64** version of *Fields of Mistria* (NPC Studio).

> **Legal Notice:** This repository and all prebuilt GitHub Release APKs contain **zero copyrighted game files, assets, shaders, or lifted game code**. You must supply your own legally owned **Linux x86-64** PC copy of *Fields of Mistria*.

![Fields of Mistria Title Screen verified via Linux host OpenGL ES 3.2 (#version 300 es)](docs/images/host-gles3-title.png)
*Linux-host verification under OpenGL ES 3.2 (`FOM_FORCE_GLES=1`, Mesa llvmpipe, 1280×720) confirming `#version 300 es` shader compilation, FMOD 48 kHz audio streaming, and clean runtime execution. On-device Android hardware testing is pending a connected test device.*

---

## Features

- **Dual-Mode Clean-Room Runtime**:
  - **Prebuilt Clean-Room Lazy JIT APK** (GitHub Releases): Compiles x86-64 ELF64 functions to native ARM64 on-device via Cranelift and persists them in an ASLR-safe disk cache (`jit_cache/`). Zero game data inside the APK.
  - **Self-Build ARM64 AOT APK** (`./build.sh --aot "/path/to/Fields of Mistria"`): Precompiles all **29,058 functions** across `FieldsOfMistria`, `libfmod.so.14`, and `libfmodstudio.so.14` to native ARM64 on your PC in ~8 seconds and bundles the code cache into a personal APK (with automatic Lazy-JIT fallback).
- **Native OpenGL ES 3.0+ Renderer**: *Fields of Mistria*'s `glow` backend natively ships `#version 300 es` shaders — runs directly on Android EGL / OpenGL ES 3.0+ across Adreno and Mali GPUs without Vulkan or DXVK translation overhead.
- **FMOD Studio 2.03 Audio → SDL3 / AAudio**: Intercepts FMOD's `libasound.so.2` (`dlopen`) audio output and streams 48 kHz stereo PCM cleanly through native SDL 3.4.8 AudioStream.
- **Bilingual Android Launcher (English & German)**: Automatically follows Android system language (`values/` + `values-de/`).
- **Easy On-Device Import**: Supports Android SAF **Folder Picker**, **ZIP / ZIP64 Archive Import**, and **SD Card** storage discovery (`getExternalFilesDirs`) with fail-fast Linux ELF64 `x86-64` validation.
- **Accessible Saves & Backup**: Stores saves in `Android/media/ch.plum.fieldsofmistria/FieldsOfMistria/saves/` (accessible without root) plus 1-tap **Export Saves (.zip)** and **Import Saves (.zip)** in the launcher.
- **Controls**: Full native Bluetooth/USB gamepad support via SDL3, responsive farming-RPG touch overlay (`Auto` hide on controller / `Always On` / `Off`), direct tap-through on menus, and Android Back → Escape.
- **1-Tap Diagnostics**: **Copy Log** and **Export Log (GitHub)** (`ACTION_CREATE_DOCUMENT`) with an automatic 6-line device/GPU/settings diagnostic header.
- **Android 15/16 Ready**: ARMv8.0-A compatible (`-march=armv8-a -moutline-atomics`), 16-KiB page aligned (`extractNativeLibs="false"`, `p_align=0x4000`, `zipalign -P 16`), signed v2+v3 (`--v4-signing-enabled false`).

---

## Quick Start (Prebuilt Clean-Room Lazy JIT APK)

1. Download `FieldsOfMistria-Android-Lazy-*.apk` from **GitHub Releases** and install it on your `arm64-v8a` Android 10+ device.
2. Copy your legally owned **Linux x86-64** *Fields of Mistria* installation folder (or a `.zip` archive of it) to your phone. Required files:
   - `FieldsOfMistria` (Linux x86-64 ELF64 binary)
   - `assets.zip`
   - `Maybe.toml`
   - `libfmod.so.14`
   - `libfmodstudio.so.14`
   *(Note: Windows `.exe` builds are not supported.)*
3. Open the **Fields of Mistria** launcher, tap **Import Folder** or **Import ZIP**, select your files, and tap **Play**.
   - First launch compiles scripts and populates the persistent ARM64 JIT cache; subsequent launches start much faster.

---

## Building from Source (Docker — Lazy JIT & Self-Build AOT)

Requires Docker (or Podman) and `python3` / `curl`.

### 1. Build the Clean-Room Lazy JIT APK (no game files required)
```bash
./build.sh --lazy
```
Output: `out/FieldsOfMistria-Android-Lazy-0.1.0.apk` + `out/SHA256SUMS.txt`.

### 2. Self-Build ARM64 AOT APK (maximum startup & CPU performance)
Point `./build.sh --aot` at your own Linux x86-64 *Fields of Mistria* directory:
```bash
./build.sh --aot "/path/to/Fields of Mistria"
```
This compiles all 29,058 ELF64 functions to native `aarch64-linux-android` (~70 MiB code cache) and packages a personal `out/FieldsOfMistria-Android-AOT-0.1.0.apk` (never redistribute AOT APKs). Any dynamically reached edge block automatically falls back to the built-in Lazy JIT.

### Custom Signing Key (Optional)
```bash
FOM_KEYSTORE=/path/to/my.keystore \
FOM_KEYSTORE_PASSWORD=secret \
FOM_KEY_ALIAS=myalias \
FOM_KEY_PASSWORD=secret \
./build.sh --lazy
```

---

## Architecture Overview

| Component | Path | Role |
|---|---|---|
| Cranelift ARM64/x86-64 JIT & AOT | `jit/` | Clean-room x86-64 (`iced-x86`) → Cranelift IR → native code + relocatable disk cache |
| 3-Module ELF64 Loader & Runtime | `runtime/src/elf_loader.c`, `libc_bridge.c` | Maps `FieldsOfMistria` + `libfmod*.so.14`, PT_TLS, `.eh_frame`, futex/pthread/glibc syscalls |
| SDL3 3.4.8 Bridge | `runtime/src/sdl3_bridge.c` | All 60 SDL3 imports, GLES 3.0 context override, touch→mouse, FPS cap, lifecycle audio pause |
| OpenGL ES 3.0+ Bridge | `runtime/src/gl_bridge.c`, `gl_thunks.c` | Direct GL/GLES function dispatch preserving native `#version 300 es` detection |
| FMOD ALSA & Offline Steam | `runtime/src/fmod_steam_bridge.c` | `dlopen("libasound.so.2")` → SDL3 AudioStream + offline `SteamAPI_*` stubs |
| Android Launcher & Activity | `android/` | Bilingual EN/DE UI, SAF folder/ZIP64 importer, accessible saves, touch overlay, GitHub log export |

## License

Clean-room runtime, JIT, and Android launcher code are licensed under the MIT License (see [LICENSE](LICENSE)). *Fields of Mistria* is © NPC Studio.
