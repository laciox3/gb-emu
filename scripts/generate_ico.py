#!/usr/bin/env python3
"""
Generates a multi-resolution Windows AppIcon.ico (32x32, 64x64, 256x256 PNG-backed ICO)
using pure Python standard library (zero external dependencies).
"""

import math
import struct
import sys
import zlib
from pathlib import Path


def sdf_rbox(x: float, y: float, hx: float, hy: float, r: float) -> float:
    qx = abs(x) - (hx - r)
    qy = abs(y) - (hy - r)
    return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - r


def make_icon_png_bytes(size: int) -> bytes:
    buf = bytearray(size * size * 4)
    half = size * 0.5
    scale = size / 512.0

    for py in range(size):
        y = (py + 0.5 - half) / scale
        row_off = py * size * 4
        for px in range(size):
            x = (px + 0.5 - half) / scale

            d_bg = sdf_rbox(x, y, 224.0, 224.0, 96.0)
            if d_bg > 1.0:
                continue

            bg_cov = min(max(0.5 - d_bg * scale, 0.0), 1.0)

            t = (y + 224.0) / 448.0
            base_g = 48.0 * (1.0 - t) + 34.0 * t

            r_gb = 48.0 if (x > 0.0 and y > 0.0) else 18.0
            d_gb = sdf_rbox(x, y, 96.0, 130.0, r_gb)

            r_scr = 22.0 if (x > 0.0 and (y + 43.0) > 0.0) else 11.0
            d_scr = sdf_rbox(x, y + 43.0, 70.0, 50.0, r_scr)

            d_dh = sdf_rbox(x + 43.0, y - 54.0, 27.0, 9.0, 3.2)
            d_dv = sdf_rbox(x + 43.0, y - 54.0, 9.0, 27.0, 3.2)
            d_dpad = min(d_dh, d_dv)

            d_bb = math.hypot(x - 29.0, y - 63.0) - 13.5
            d_ba = math.hypot(x - 59.0, y - 47.0) - 13.5

            ca, sa = 0.9063, 0.4226
            sx1 = (x + 13.5) * ca - (y - 100.0) * sa
            sy1 = (x + 13.5) * sa + (y - 100.0) * ca
            sx2 = (x - 13.5) * ca - (y - 100.0) * sa
            sy2 = (x - 13.5) * sa + (y - 100.0) * ca
            d_sel = sdf_rbox(sx1, sy1, 11.0, 3.8, 3.2)
            d_sta = sdf_rbox(sx2, sy2, 11.0, 3.8, 3.2)

            cutouts = min(d_scr, d_dpad, d_bb, d_ba, d_sel, d_sta)
            d_icon = max(d_gb, -cutouts)
            fg_cov = min(max(0.5 - d_icon * scale, 0.0), 1.0)

            fg_g = 226.0
            c = int(round(base_g * (1.0 - fg_cov) + fg_g * fg_cov))
            a = int(round(bg_cov * 255.0))

            idx = row_off + px * 4
            buf[idx] = c
            buf[idx + 1] = c
            buf[idx + 2] = c
            buf[idx + 3] = a

    def png_chunk(tag: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw_rows = bytearray()
    stride = size * 4
    for row_y in range(size):
        raw_rows.append(0)
        raw_rows.extend(buf[row_y * stride : (row_y + 1) * stride])

    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
        + png_chunk(b"IDAT", zlib.compress(bytes(raw_rows), 6))
        + png_chunk(b"IEND", b"")
    )


def build_ico(dest_ico: Path) -> None:
    sizes = [32, 64, 256]
    png_blobs = [(sz, make_icon_png_bytes(sz)) for sz in sizes]

    header = struct.pack("<HHH", 0, 1, len(png_blobs))
    offset = 6 + 16 * len(png_blobs)
    directory = bytearray()
    payload = bytearray()

    for sz, blob in png_blobs:
        dim_byte = 0 if sz >= 256 else sz
        directory.extend(
            struct.pack("<BBBBHHII", dim_byte, dim_byte, 0, 0, 1, 32, len(blob), offset)
        )
        payload.extend(blob)
        offset += len(blob)

    dest_ico.parent.mkdir(parents=True, exist_ok=True)
    dest_ico.write_bytes(header + bytes(directory) + bytes(payload))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: generate_ico.py <output.ico>")
        sys.exit(1)
    out = Path(sys.argv[1])
    build_ico(out)
    print(f"Generated Windows icon: {out}")
