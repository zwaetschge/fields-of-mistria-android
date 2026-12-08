#!/usr/bin/env python3
"""Generate clean-room procedural pixel-art launcher icons (zero copyrighted assets)."""
import math
import os
import struct
import zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
RES = os.path.join(ROOT, "android", "app", "src", "main", "res")

SIZES = {
    "mipmap-mdpi": 48,
    "mipmap-hdpi": 72,
    "mipmap-xhdpi": 96,
    "mipmap-xxhdpi": 144,
    "mipmap-xxxhdpi": 192,
}


def encode_png(w: int, h: int, rgba: bytearray) -> bytes:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw.extend(rgba[y * stride:(y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")


def render_icon(size: int) -> bytearray:
    """Cozy pastel pixel-art meadow & golden sunrise emblem."""
    rgba = bytearray(size * size * 4)
    grid = 24  # crisp pixel-art aesthetic scaled cleanly to mipmap size
    for y in range(size):
        gy = int(y * grid / size)
        for x in range(size):
            gx = int(x * grid / size)
            nx = (x + 0.5) / size * 2.0 - 1.0
            ny = (y + 0.5) / size * 2.0 - 1.0

            # Rounded squircle mask
            sq = abs(nx) ** 4.2 + abs(ny) ** 4.2
            if sq > 1.0:
                continue

            # Soft lavender-to-peach twilight sky gradient
            t = gy / float(grid - 1)
            r = int(118 + 112 * t)
            g = int(112 + 86 * t)
            b = int(196 + 24 * (1.0 - t))

            # Warm golden sun behind rolling hills
            dx = (gx - 12.0) / 5.2
            dy = (gy - 9.0) / 5.2
            dist = math.hypot(dx, dy)
            if dist < 1.0:
                r, g, b = 255, 224, 134
                if dist < 0.65:
                    r, g, b = 255, 245, 196

            # Distant sage hill
            hill1 = 13.5 + 1.8 * math.sin((gx + 2.0) * 0.35)
            if gy >= hill1:
                r, g, b = 104, 166, 124

            # Foreground meadow hill
            hill2 = 15.8 + 1.5 * math.cos((gx - 1.0) * 0.32)
            if gy >= hill2:
                r, g, b = 72, 138, 92
                if (gx + gy) % 5 == 0 and gy > hill2 + 1:
                    r, g, b = 90, 158, 106

            # Golden wheat / sprout centerpiece (pixel grid)
            if gx == 12 and 10 <= gy <= 19:
                r, g, b = 248, 206, 98
            elif (gx, gy) in {
                (11, 11), (13, 11), (10, 12), (14, 12),
                (11, 13), (13, 13), (10, 14), (14, 14),
                (11, 15), (13, 15), (12, 9),
            }:
                r, g, b = 255, 232, 138
            elif (gx, gy) in {(10, 17), (11, 17), (13, 17), (14, 17), (9, 16), (15, 16)}:
                r, g, b = 154, 218, 130

            # Tiny pixel sparkle stars in upper sky
            if (gx, gy) in {(5, 4), (18, 5), (7, 7), (19, 8)}:
                r, g, b = 255, 250, 230

            # Crisp warm cream inner border
            if sq > 0.80:
                r, g, b = 248, 236, 214

            a = 255
            if sq > 0.94:
                a = max(0, min(255, int((1.0 - sq) / 0.06 * 255)))

            i = (y * size + x) * 4
            rgba[i] = max(0, min(255, r))
            rgba[i + 1] = max(0, min(255, g))
            rgba[i + 2] = max(0, min(255, b))
            rgba[i + 3] = a
    return rgba


def main() -> None:
    for folder, size in SIZES.items():
        d = os.path.join(RES, folder)
        os.makedirs(d, exist_ok=True)
        out = os.path.join(d, "ic_launcher.png")
        with open(out, "wb") as f:
            f.write(encode_png(size, size, render_icon(size)))
        print(f"wrote {out} ({size}x{size})")


if __name__ == "__main__":
    main()
