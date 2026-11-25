#!/usr/bin/env python3
"""Generates the sample textures (plain PNG files, no libraries needed).

  resources/textures/fine_checker.png    black and white checker with 2x2 pixel cells: shimmers when far away without mipmaps
  resources/textures/pixel_heart.png     a 16x16 pixel-art heart: stays crisp with a nearest filter, blurs with a linear one

Run:  mise run assets:textures   (python3 tools/make_textures.py)
"""
import os
import struct
import zlib

ROOT = os.path.join(os.path.dirname(__file__), "..")


def png(path, width, height, pixel):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    raw = b"".join(b"\x00" + b"".join(bytes(pixel(x, y)) for x in range(width)) for y in range(height))

    def chunk(kind, payload):
        body = kind + payload
        return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(data)
    print("wrote", os.path.normpath(path))


def fine_checker(x, y):
    value = 230 if ((x // 2) + (y // 2)) % 2 == 0 else 25
    return (value, value, value)


HEART = [
    "................",
    "................",
    "..RRRR....RRRR..",
    ".RRWWRR..RRRRRR.",
    ".RWWRRRRRRRRRRR.",
    ".RWRRRRRRRRRRRR.",
    ".RRRRRRRRRRRRRR.",
    ".RRRRRRRRRRRRRR.",
    "..RRRRRRRRRRRR..",
    "...RRRRRRRRRR...",
    "....RRRRRRRR....",
    ".....RRRRRR.....",
    "......RRRR......",
    ".......RR.......",
    "................",
    "................",
]
HEART_COLORS = {".": (40, 44, 70), "R": (220, 40, 60), "W": (255, 190, 200)}


def pixel_heart(x, y):
    return HEART_COLORS[HEART[y][x]]


png(os.path.join(ROOT, "resources", "textures", "fine_checker.png"), 32, 32, fine_checker)
png(os.path.join(ROOT, "resources", "textures", "pixel_heart.png"), 16, 16, pixel_heart)
