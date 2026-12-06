#!/usr/bin/env python3
"""Generate a clean macOS .icns icon using pure Python PNGs + iconutil."""

from __future__ import annotations

import argparse
import math
import pathlib
import shutil
import struct
import subprocess
import tempfile
import zlib


def _png_chunk(tag: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(tag + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)


def _encode_png(size: int, pixels: bytearray) -> bytes:
    raw = bytearray()
    stride = size * 4
    for y in range(size):
        raw.append(0)
        raw.extend(pixels[y * stride : (y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(bytes(raw), 6))
        + _png_chunk(b"IEND", b"")
    )


def _render_icon(size: int, style: str) -> bytes:
    buf = bytearray(size * size * 4)
    # Rounded-square background + shield/emblem geometry in normalized [-1, 1] coords
    # Builder: slate-navy + steel-blue/gold; Game: deep-crimson/obsidian + bronze/gold
    if style == "builder":
        bg_top = (28, 38, 56)
        bg_bot = (16, 22, 34)
        accent_hi = (224, 178, 88)
        accent_lo = (148, 108, 42)
        inner_fill = (44, 62, 92)
    else:
        bg_top = (44, 24, 24)
        bg_bot = (20, 14, 16)
        accent_hi = (232, 186, 94)
        accent_lo = (166, 114, 42)
        inner_fill = (82, 34, 34)

    margin = 0.08
    corner = 0.22
    for py in range(size):
        ny = (py + 0.5) / size * 2.0 - 1.0
        t = (py + 0.5) / size
        for px in range(size):
            nx = (px + 0.5) / size * 2.0 - 1.0
            # Signed distance to rounded rect [-1+margin, 1-margin]
            ax = abs(nx) - (1.0 - margin - corner)
            ay = abs(ny) - (1.0 - margin - corner)
            dx = max(ax, 0.0)
            dy = max(ay, 0.0)
            dist = math.hypot(dx, dy) + min(max(ax, ay), 0.0) - corner
            if dist > 0.02:
                continue
            alpha = 1.0 if dist < -0.02 else max(0.0, min(1.0, (0.02 - dist) / 0.04))

            r = bg_top[0] * (1.0 - t) + bg_bot[0] * t
            g = bg_top[1] * (1.0 - t) + bg_bot[1] * t
            b = bg_top[2] * (1.0 - t) + bg_bot[2] * t

            # Subtle gold/bronze border ring
            if -0.065 < dist <= 0.0:
                r, g, b = accent_lo[0] * 0.6 + r * 0.4, accent_lo[1] * 0.6 + g * 0.4, accent_lo[2] * 0.6 + b * 0.4

            # Shield / crest in center
            sx = abs(nx)
            sy = ny
            in_shield = False
            shield_border = False
            if -0.52 <= sy <= 0.56:
                half_w = 0.46 if sy < 0.05 else 0.46 * max(0.0, 1.0 - ((sy - 0.05) / 0.51) ** 1.35)
                if sx <= half_w:
                    in_shield = True
                    if sx >= half_w - 0.055 or sy <= -0.465:
                        shield_border = True

            if in_shield:
                if shield_border:
                    mix = max(0.0, min(1.0, 0.5 - ny * 0.6))
                    r = accent_lo[0] * (1 - mix) + accent_hi[0] * mix
                    g = accent_lo[1] * (1 - mix) + accent_hi[1] * mix
                    b = accent_lo[2] * (1 - mix) + accent_hi[2] * mix
                else:
                    r, g, b = inner_fill
                    # Center emblem: Builder = hammer/gear bar, Game = sword/chevron
                    if style == "builder":
                        if (abs(nx) < 0.075 and -0.25 <= ny <= 0.30) or (abs(ny + 0.14) < 0.085 and abs(nx) < 0.24):
                            r, g, b = accent_hi
                    else:
                        if (abs(nx) < 0.055 and -0.32 <= ny <= 0.32) or (abs(ny + 0.06) < 0.055 and abs(nx) < 0.22):
                            r, g, b = accent_hi

            idx = (py * size + px) * 4
            buf[idx] = int(max(0, min(255, r)))
            buf[idx + 1] = int(max(0, min(255, g)))
            buf[idx + 2] = int(max(0, min(255, b)))
            buf[idx + 3] = int(max(0, min(255, alpha * 255)))
    return _encode_png(size, buf)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--style", choices=["game", "builder"], default="game")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    out_path = pathlib.Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="mfmtw-icon.") as tmp:
        iconset = pathlib.Path(tmp) / "AppIcon.iconset"
        iconset.mkdir()
        specs = [
            (16, "icon_16x16.png"),
            (32, "icon_16x16@2x.png"),
            (32, "icon_32x32.png"),
            (64, "icon_32x32@2x.png"),
            (128, "icon_128x128.png"),
            (256, "icon_128x128@2x.png"),
            (256, "icon_256x256.png"),
            (512, "icon_256x256@2x.png"),
            (512, "icon_512x512.png"),
            (1024, "icon_512x512@2x.png"),
        ]
        cache: dict[int, bytes] = {}
        for sz, name in specs:
            if sz not in cache:
                cache[sz] = _render_icon(sz, args.style)
            (iconset / name).write_bytes(cache[sz])
        subprocess.run(
            ["/usr/bin/iconutil", "-c", "icns", str(iconset), "-o", str(out_path)],
            check=True,
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
