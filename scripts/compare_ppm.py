#!/usr/bin/env python3
"""Compares two PPM (P6) images pixel by pixel.

Usage: compare_ppm.py a.ppm b.ppm
Prints the size, the number of differing pixels and the largest channel difference. Exit code 0 only if identical.
"""
import sys


def read_ppm(path):
    data = open(path, "rb").read()
    index, tokens = 0, []
    while len(tokens) < 4:
        while data[index:index + 1].isspace():
            index += 1
        start = index
        while not data[index:index + 1].isspace():
            index += 1
        tokens.append(data[start:index])
    index += 1
    width, height = int(tokens[1]), int(tokens[2])
    return width, height, data[index:index + width * height * 3]


w1, h1, a = read_ppm(sys.argv[1])
w2, h2, b = read_ppm(sys.argv[2])
print(f"A: {w1}x{h1}   B: {w2}x{h2}")
if (w1, h1) != (w2, h2):
    print("different sizes")
    sys.exit(2)

differing, largest = 0, 0
for i in range(0, len(a), 3):
    if a[i:i + 3] != b[i:i + 3]:
        differing += 1
        largest = max(largest, max(abs(a[i + c] - b[i + c]) for c in range(3)))
print(f"differing pixels: {differing} of {w1 * h1}   largest channel difference: {largest}")
sys.exit(0 if differing == 0 else 1)
