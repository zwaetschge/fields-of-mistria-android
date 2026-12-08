#!/usr/bin/env bash
# Fetch open-source third-party dependencies (SDL3 3.4.8) into third_party/ (gitignored).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SDL_VER="3.4.8"
SDL_DIR="$ROOT/third_party/SDL3-${SDL_VER}"

if [ -f "$SDL_DIR/CMakeLists.txt" ]; then
    echo "SDL3 ${SDL_VER} already present at $SDL_DIR"
    exit 0
fi

mkdir -p "$ROOT/third_party"
URL="https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VER}/SDL3-${SDL_VER}.tar.gz"
TMP="$ROOT/third_party/SDL3-${SDL_VER}.tar.gz"

echo "Downloading SDL3 ${SDL_VER} from ${URL}..."
curl -fL --retry 3 "$URL" -o "$TMP"
tar -xzf "$TMP" -C "$ROOT/third_party"
rm -f "$TMP"
echo "Extracted SDL3 ${SDL_VER} -> $SDL_DIR"
