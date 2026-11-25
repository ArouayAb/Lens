#!/usr/bin/env python3
"""Converts a PPM (P6) image, as written by the Vulkan screenshot layer, to a PNG.

Usage: ppm2png.py input.ppm output.png [target_width]
No third-party packages needed (PNG is written with zlib).
"""
import struct
import sys
import zlib


def read_ppm(path):
    data = open(path, "rb").read()
    index, tokens = 0, []
    while len(tokens) < 4:  # magic, width, height, maxval
        while data[index:index + 1].isspace():
            index += 1
        start = index
        while not data[index:index + 1].isspace():
            index += 1
        tokens.append(data[start:index])
    index += 1  # single whitespace byte before the pixels
    assert tokens[0] == b"P6", "not a binary PPM"
    width, height = int(tokens[1]), int(tokens[2])
    return width, height, data[index:index + width * height * 3]


def downscale(width, height, pixels, factor):
    if factor <= 1:
        return width, height, pixels
    new_w, new_h = width // factor, height // factor
    out = bytearray()
    for y in range(new_h):
        row = pixels[y * factor * width * 3:(y * factor + 1) * width * 3]
        out += b"".join(row[x * factor * 3:x * factor * 3 + 3] for x in range(new_w))
    return new_w, new_h, bytes(out)


def write_png(path, width, height, rgb):
    raw = b"".join(b"\x00" + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))

    def chunk(kind, payload):
        body = kind + payload
        return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6))
    png += chunk(b"IEND", b"")
    open(path, "wb").write(png)


if __name__ == "__main__":
    source, target = sys.argv[1], sys.argv[2]
    target_width = int(sys.argv[3]) if len(sys.argv) > 3 else 960
    w, h, px = read_ppm(source)
    w, h, px = downscale(w, h, px, max(1, w // target_width))
    write_png(target, w, h, px)
    print(f"{target}: {w}x{h}")
