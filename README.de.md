# Fields of Mistria — Android-Kompatibilitätsport (`arm64-v8a`)

**[English (README.md)](README.md)**

Ein Clean-Room-Kompatibilitätsport und dynamischer Recompiler für Android (`arm64-v8a`, Android 10+ / API 29+) für die **Linux-x86-64**-Version von *Fields of Mistria* (NPC Studio).

> **Rechtlicher Hinweis:** Dieses Repository und alle vorgefertigten GitHub-Release-APKs enthalten **keinerlei urheberrechtlich geschützte Spieldateien, Assets, Shader oder dekompilierten Spielcode**. Du benötigst deine eigene legal erworbene **Linux-x86-64**-PC-Version von *Fields of Mistria*.

![Fields of Mistria Titelbildschirm verifiziert über Linux-Host OpenGL ES 3.2 (#version 300 es)](docs/images/host-gles3-title.png)
*Linux-Host-Verifikation unter OpenGL ES 3.2 (`FOM_FORCE_GLES=1`, Mesa llvmpipe, 1280×720): bestätigt `#version 300 es`-Shaderkompilierung, FMOD-48-kHz-Audio-Streaming und sauberen Laufzeitstart. Ein Hardware-Test direkt auf einem verbundenen Android-Gerät steht noch aus.*

---

## Funktionen

- **Dual-Mode Clean-Room-Laufzeit**:
  - **Vorgefertigte Clean-Room Lazy-JIT-APK** (GitHub Releases): Kompiliert x86-64-ELF64-Funktionen direkt auf dem Gerät via Cranelift nach ARM64 und speichert sie in einem ASLR-sicheren Cache (`jit_cache/`). Null Spieldateien in der APK.
  - **Self-Build ARM64 AOT-APK** (`./build.sh --aot "/pfad/zu/Fields of Mistria"`): Vorkompiliert alle **29.058 Funktionen** aus `FieldsOfMistria`, `libfmod.so.14` und `libfmodstudio.so.14` in ca. 8 Sekunden am PC nach ARM64 und bündelt den Code-Cache in deine persönliche APK (mit automatischem Lazy-JIT-Fallback).
- **Nativer OpenGL-ES-3.0+-Renderer**: Das `glow`-Backend von *Fields of Mistria* bringt bereits native `#version 300 es`-Shader mit — läuft direkt über Android EGL / OpenGL ES 3.0+ auf Adreno- und Mali-GPUs ganz ohne Vulkan-/DXVK-Overhead.
- **FMOD Studio 2.03 Audio → SDL3 / AAudio**: Fängt FMODs `libasound.so.2`-Audioausgabe per `dlopen` ab und streamt 48-kHz-Stereo-PCM sauber über SDL 3.4.8 AudioStream.
- **Zweisprachiger Android-Launcher (Deutsch & Englisch)**: Folgt automatisch der Android-Systemsprache (`values/` + `values-de/`).
- **Einfacher Import auf dem Gerät**: Unterstützt **Ordner-Import (SAF)**, **ZIP-/ZIP64-Archiv-Import** sowie **SD-Karten-Erkennung** (`getExternalFilesDirs`) mit Fail-Fast-Prüfung auf gültige Linux-ELF64-x86-64-Binärdateien.
- **Zugängliche Spielstände & Backup**: Speichert unter `Android/media/ch.plum.fieldsofmistria/FieldsOfMistria/saves/` (ohne Root zugänglich) plus 1-Tap **Spielstände exportieren (.zip)** und **Spielstände importieren (.zip)**.
- **Steuerung**: Nativer Bluetooth-/USB-Controller-Support via SDL3, Touch-Overlay für Farming-RPGs (`Auto` bei Controller ausblenden / `Immer ein` / `Aus`), direktes Antippen von Menüs ohne verschluckte Klicks und Android-Zurück → Escape.
- **1-Tap-Diagnose**: **Log kopieren** und **Log für GitHub exportieren** (`ACTION_CREATE_DOCUMENT`) inkl. 6-Zeilen-Diagnoseheader.
- **Android 15/16 kompatibel**: ARMv8.0-A-kompatibel (`-march=armv8-a -moutline-atomics`), 16-KiB-Page-Alignment (`extractNativeLibs="false"`, `p_align=0x4000`, `zipalign -P 16`), v2+v3-signiert (`--v4-signing-enabled false`).

---

## Schnellstart (Clean-Room Lazy-JIT-APK)

1. Lade `FieldsOfMistria-Android-Lazy-*.apk` von **GitHub Releases** herunter und installiere sie auf deinem `arm64-v8a`-Android-Gerät (Android 10+).
2. Kopiere deinen eigenen **Linux-x86-64**-Ordner von *Fields of Mistria* (oder ein `.zip`-Archiv davon) auf das Gerät. Benötigte Dateien:
   - `FieldsOfMistria` (Linux-x86-64-ELF64-Programm)
   - `assets.zip`
   - `Maybe.toml`
   - `libfmod.so.14`
   - `libfmodstudio.so.14`
   *(Hinweis: Windows-Builds mit `.exe` werden nicht unterstützt.)*
3. Öffne den **Fields of Mistria**-Launcher, tippe auf **Ordner importieren** oder **ZIP importieren**, wähle deine Dateien aus und starte das Spiel über **Spielen**.
   - Der erste Start kompiliert die Spielskripte und füllt den persistenten ARM64-JIT-Cache; spätere Starts sind deutlich schneller.

---

## Selbst bauen (Docker — Lazy JIT & Self-Build AOT)

Benötigt Docker (oder Podman) sowie `python3` / `curl`.

### 1. Clean-Room Lazy-JIT-APK bauen (ohne Spieldateien)
```bash
./build.sh --lazy
```
Ergebnis: `out/FieldsOfMistria-Android-Lazy-0.1.0.apk` + `out/SHA256SUMS.txt`.

### 2. Persönliche ARM64 AOT-APK selbst bauen (maximale Start- & CPU-Leistung)
Übergib deinen eigenen Linux-x86-64-Ordner von *Fields of Mistria* an `./build.sh --aot`:
```bash
./build.sh --aot "/pfad/zu/Fields of Mistria"
```
Kompiliert alle 29.058 ELF64-Funktionen nach `aarch64-linux-android` (~70 MiB Code-Cache) und erzeugt `out/FieldsOfMistria-Android-AOT-0.1.0.apk` für den persönlichen Gebrauch (AOT-APKs niemals weiterverbreiten).

---

## Lizenz

Clean-Room-Laufzeit, JIT und Android-Launcher stehen unter der MIT-Lizenz (siehe [LICENSE](LICENSE)). *Fields of Mistria* ist © NPC Studio.
