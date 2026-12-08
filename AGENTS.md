# Fields of Mistria — Android Compatibility Port (`arm64-v8a`)

## Architecture
- **Engine**: NPC Studio's Rust engine (`Maybe.toml`, native Linux x86-64 ELF64 binary `FieldsOfMistria`, GML script runner, `glow` OpenGL/GLES renderer, FMOD Studio 2.03).
- **Two Modes (Dual-Mode Standard)**:
  - **Clean-Room Lazy JIT (`./build.sh --lazy`, default GitHub Release APK)**: Contains ZERO copyrighted game files, lifted code, or assets. Uses a clean-room Rust Cranelift ARM64 JIT (`jit/` -> `libfomjit.a`) to compile Linux x86-64 ELF64 functions on-device into an ASLR-safe persistent cache (`user/jit_cache/fomjit-v1-aarch64-*.bin`).
  - **Self-Build ARM64 AOT (`./build.sh --aot "/path/to/Fields of Mistria"`)**: Precompiles all 3 Linux x86-64 ELF64 modules (`FieldsOfMistria`, `libfmod.so.14`, `libfmodstudio.so.14` — `29,058` functions) ahead of time into `android/app/src/main/assets/aot/` on your PC (~8s), bundled into a personal AOT APK with automatic Lazy-JIT fallback.
- **Graphics**: Native OpenGL ES 3.0+ via EGL (`runtime/src/gl_bridge.c`, `runtime/src/gl_thunks.c`). *Fields of Mistria*'s `glow` renderer natively selects its built-in `#version 300 es` shader path when given an OpenGL ES 3.0+ context — no Vulkan/DXVK translation layer required.
- **Audio**: FMOD Studio 2.03 (`libfmod.so.14`, `libfmodstudio.so.14`) dynamically `dlopen`s `libasound.so.2`, which `runtime/src/fmod_steam_bridge.c` intercepts and routes to SDL3 3.4.8 `SDL_AudioStream` (AAudio on Android).
- **Input**: Native SDL3 3.4.8 (`runtime/src/sdl3_bridge.c`). Bluetooth/USB controllers work natively through SDL3; on-screen touch controls (`MistriaActivity.java`) never swallow open-screen menu taps, auto-hide on physical controller input (`Auto` | `Always On` | `Off`), and map Android Back to Escape.
- **Steam**: Offline-stubbed in `runtime/src/fmod_steam_bridge.c` (`SteamAPI_InitFlat -> 0`).

## Key Directories
- `jit/` — Clean-room Rust Cranelift ARM64/x86-64 JIT (`iced-x86` + `cranelift-codegen`) + `aot_compile` CLI.
- `runtime/src/` — Clean-room 3-module ELF64 dynamic loader, glibc/pthread/syscall/TLS bridge, SDL3 bridge, GLES3 thunk & compatibility layer, FMOD ALSA->SDL3 audio shim, offline Steam stubs.
- `host/` — Linux x86-64 verification host (`fom-host`, supports `FOM_FORCE_GLES=1` and `FOM_SCREENSHOT`).
- `android/` — Android Gradle project (`ch.plum.fieldsofmistria`), bilingual EN/DE launcher (`Launcher.java`, `GameImporter.java`), SDL3 game activity & touch overlay (`MistriaActivity.java`), native entry (`android/native/android_main.c`).
- `tools/` — `fetch_deps.sh`, `build_android_so.sh`, `make_icon.py`.
- `docker/` — Reproducible Ubuntu 24.04 + Rust + Android NDK 27 + SDK 35 Dockerfile.
- `scripts/audit-clean-tree.py` — Mandatory pre-release IP/binary/privacy audit.

## Repository Rules
- **Never commit copyrighted game files, lifted code, or build outputs**: `ref/`, `work/`, `build/`, `out/`, `third_party/`, `jit/target/`, `*.apk`, `*.so`, `*.bin`, `*.keystore` are gitignored.
- **Clean-tree audit**: Run `python3 scripts/audit-clean-tree.py` before every release; it must exit 0 with 0 findings.
- **Bilingual EN/DE Launcher**: All user-facing Android strings must live in `android/app/src/main/res/values/strings.xml` (EN) and `res/values-de/strings.xml` (DE); never hardcode UI text in Java.
- **16-KiB Page Alignment & ARMv8.0-A**: Keep `-march=armv8-a -moutline-atomics`, `-Wl,-z,max-page-size=16384`, `extractNativeLibs="false"`, `zipalign -P 16 4`, and v2+v3 signing (`--v4-signing-enabled false`).
