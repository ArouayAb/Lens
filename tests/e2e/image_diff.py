#!/usr/bin/env python3
"""Compares two PNG pictures with a tolerance, for the end-to-end tests. Needs nothing but Python (no Pillow).

Usage: image_diff.py actual.png golden.png [--mean 2.0] [--outliers 0.02] [--outlier-level 24]
  --mean           largest allowed mean difference per channel (0-255)
  --outliers       largest allowed share of pixels that differ by more than --outlier-level in some channel
Exit code 0: close enough. 1: too different. 77: the first picture does not exist (a test that needs a GPU skips itself that way).
Reads 8-bit, non-interlaced PNGs (what Lens writes). Different GPUs and drivers may differ by a little, which is why there is a tolerance.
"""
import argparse
import os
import struct
import sys
import zlib


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path} is not a PNG")
    position, chunks, header = 8, [], None
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        body = data[position + 8:position + 8 + length]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            chunks.append(body)
        position += 12 + length
    width, height, depth, color_type, _, _, interlace = header
    if depth != 8 or interlace != 0 or color_type not in (2, 6):
        raise ValueError(f"{path}: only 8-bit RGB/RGBA PNGs without interlacing are supported")
    channels = 4 if color_type == 6 else 3
    raw = zlib.decompress(b"".join(chunks))
    stride = width * channels
    rows, previous = [], bytearray(stride)
    index = 0
    for _ in range(height):
        filter_type = raw[index]
        line = bytearray(raw[index + 1:index + 1 + stride])
        index += 1 + stride
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            upper_left = previous[i - channels] if i >= channels else 0
            if filter_type == 1:
                line[i] = (line[i] + left) & 255
            elif filter_type == 2:
                line[i] = (line[i] + up) & 255
            elif filter_type == 3:
                line[i] = (line[i] + (left + up) // 2) & 255
            elif filter_type == 4:
                estimate = left + up - upper_left
                distances = (abs(estimate - left), abs(estimate - up), abs(estimate - upper_left))
                best = left if distances[0] <= distances[1] and distances[0] <= distances[2] else (up if distances[1] <= distances[2] else upper_left)
                line[i] = (line[i] + best) & 255
        rows.append(line)
        previous = line
    return width, height, channels, rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("actual")
    parser.add_argument("golden")
    parser.add_argument("--mean", type=float, default=2.0)
    parser.add_argument("--outliers", type=float, default=0.02)
    parser.add_argument("--outlier-level", type=int, default=24)
    args = parser.parse_args()

    if not os.path.exists(args.actual):
        print("no picture was made (no GPU?)")
        return 77
    a_width, a_height, a_channels, a_rows = read_png(args.actual)
    g_width, g_height, g_channels, g_rows = read_png(args.golden)
    if (a_width, a_height) != (g_width, g_height):
        print(f"different sizes: {a_width}x{a_height} against {g_width}x{g_height}")
        return 1

    total, outliers, count = 0, 0, 0
    for a_line, g_line in zip(a_rows, g_rows):
        for x in range(a_width):
            worst = 0
            for channel in range(3):
                difference = abs(a_line[x * a_channels + channel] - g_line[x * g_channels + channel])
                total += difference
                worst = max(worst, difference)
            outliers += worst > args.outlier_level
            count += 1
    mean = total / (count * 3)
    share = outliers / count
    print(f"mean difference {mean:.3f} per channel (allowed {args.mean}), {share * 100:.2f}% of pixels differ a lot (allowed {args.outliers * 100:.2f}%)")
    return 0 if mean <= args.mean and share <= args.outliers else 1


if __name__ == "__main__":
    sys.exit(main())
