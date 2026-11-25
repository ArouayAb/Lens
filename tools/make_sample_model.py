#!/usr/bin/env python3
"""Generates the sample glTF model in resources/models/ (sample.gltf, sample.bin, checker.png).

The model has two nodes:
  "Crate"   a unit cube with a texture (an external PNG), translated to the left
  "Pyramid" a square pyramid with a plain orange material, translated to the right and turned 30 degrees

It exists to test the importer with a real file: external texture, material factor, node transforms.
Run:  mise run assets:model   (python3 tools/make_sample_model.py)
"""
import base64  # noqa: F401  (kept for readers who want to embed data instead)
import json
import math
import os
import struct
import zlib

OUT = os.path.join(os.path.dirname(__file__), "..", "resources", "models")
os.makedirs(OUT, exist_ok=True)


def sub(a, b): return [a[i] - b[i] for i in range(3)]
def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
def normalize(v):
    length = math.sqrt(sum(c * c for c in v))
    return [c / length for c in v]


def cube():
    h = 0.5
    faces = [  # normal, u, v  (u to the right, v up, as seen from outside)
        ([0, 0, 1], [1, 0, 0], [0, 1, 0]), ([0, 0, -1], [-1, 0, 0], [0, 1, 0]),
        ([1, 0, 0], [0, 0, -1], [0, 1, 0]), ([-1, 0, 0], [0, 0, 1], [0, 1, 0]),
        ([0, 1, 0], [1, 0, 0], [0, 0, -1]), ([0, -1, 0], [1, 0, 0], [0, 0, 1]),
    ]
    positions, normals, uvs, indices = [], [], [], []
    for n, u, v in faces:
        base = len(positions)
        centre = [c * h for c in n]
        for su, sv, uv in ((-1, -1, (0, 1)), (1, -1, (1, 1)), (1, 1, (1, 0)), (-1, 1, (0, 0))):
            positions.append([centre[i] + su * h * u[i] + sv * h * v[i] for i in range(3)])
            normals.append(n)
            uvs.append(list(uv))
        indices += [base, base + 1, base + 2, base, base + 2, base + 3]
    return positions, normals, uvs, indices


def pyramid():
    apex = [0, 0.8, 0]
    base = [[-0.5, 0, -0.5], [0.5, 0, -0.5], [0.5, 0, 0.5], [-0.5, 0, 0.5]]
    positions, normals, uvs, indices = [], [], [], []

    def triangle(a, b, c):  # counter-clockwise seen from outside
        n = normalize(cross(sub(b, a), sub(c, a)))
        start = len(positions)
        for p, uv in ((a, (0, 1)), (b, (1, 1)), (c, (0.5, 0))):
            positions.append(p); normals.append(n); uvs.append(list(uv))
        indices.extend([start, start + 1, start + 2])

    triangle(base[3], base[2], apex)  # front
    triangle(base[2], base[1], apex)  # right
    triangle(base[1], base[0], apex)  # back
    triangle(base[0], base[3], apex)  # left
    triangle(base[0], base[1], base[2]); triangle(base[0], base[2], base[3])  # bottom (faces down)
    return positions, normals, uvs, indices


blob = bytearray()
accessors, views = [], []


def add_view(data, target):
    while len(blob) % 4:
        blob.append(0)
    views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
    blob.extend(data)
    return len(views) - 1


def add_accessor(view, component, count, kind, minmax=None):
    entry = {"bufferView": view, "componentType": component, "count": count, "type": kind}
    if minmax:
        entry["min"], entry["max"] = minmax
    accessors.append(entry)
    return len(accessors) - 1


def add_mesh(positions, normals, uvs, indices, material):
    flat = lambda rows: [c for row in rows for c in row]
    pos = add_accessor(add_view(struct.pack(f"<{len(positions) * 3}f", *flat(positions)), 34962), 5126, len(positions), "VEC3",
                       ([min(p[i] for p in positions) for i in range(3)], [max(p[i] for p in positions) for i in range(3)]))
    nor = add_accessor(add_view(struct.pack(f"<{len(normals) * 3}f", *flat(normals)), 34962), 5126, len(normals), "VEC3")
    tex = add_accessor(add_view(struct.pack(f"<{len(uvs) * 2}f", *flat(uvs)), 34962), 5126, len(uvs), "VEC2")
    idx = add_accessor(add_view(struct.pack(f"<{len(indices)}H", *indices), 34963), 5123, len(indices), "SCALAR")
    return {"primitives": [{"attributes": {"POSITION": pos, "NORMAL": nor, "TEXCOORD_0": tex}, "indices": idx, "material": material}]}


meshes = [add_mesh(*cube(), material=0), add_mesh(*pyramid(), material=1)]

half = math.radians(30) / 2  # a quaternion that turns 30 degrees around Y
gltf = {
    "asset": {"version": "2.0", "generator": "Lens scripts/make_sample_model.py"},
    "scene": 0,
    "scenes": [{"nodes": [0, 1]}],
    "nodes": [
        {"name": "Crate", "mesh": 0, "translation": [-1.5, 0.5, 0.0]},
        {"name": "Pyramid", "mesh": 1, "translation": [1.5, 0.0, 0.0], "rotation": [0.0, math.sin(half), 0.0, math.cos(half)]},
    ],
    "meshes": meshes,
    "materials": [
        {"name": "CrateMaterial", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0}},
        {"name": "OrangeMaterial", "pbrMetallicRoughness": {"baseColorFactor": [0.95, 0.45, 0.1, 1.0], "metallicFactor": 0.0}},
    ],
    # A sampler with unusual settings, so the importer's mapping is tested: nearest filtering without mip levels,
    # clamp to edge horizontally and mirrored repeat vertically (OpenGL's numbers: 9728 nearest, 33071 clamp, 33648 mirror).
    "samplers": [{"magFilter": 9728, "minFilter": 9728, "wrapS": 33071, "wrapT": 33648}],
    "textures": [{"source": 0, "sampler": 0}],
    "images": [{"uri": "checker.png"}],
    "accessors": accessors,
    "bufferViews": views,
    "buffers": [{"uri": "sample.bin", "byteLength": len(blob)}],
}


def png(path, width, height, pixel):
    raw = b"".join(b"\x00" + b"".join(bytes(pixel(x, y)) for x in range(width)) for y in range(height))
    def chunk(kind, payload):
        body = kind + payload
        return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(data)


def crate_pixel(x, y):  # a wood-like grid: light squares with a dark frame
    cell = (x // 8 + y // 8) % 2
    frame = x % 32 < 2 or y % 32 < 2
    if frame:
        return (70, 40, 20)
    return (200, 150, 90) if cell else (170, 120, 70)


png(os.path.join(OUT, "checker.png"), 64, 64, crate_pixel)
open(os.path.join(OUT, "sample.bin"), "wb").write(bytes(blob))
json.dump(gltf, open(os.path.join(OUT, "sample.gltf"), "w"), indent=2)
print(f"wrote {OUT}: sample.gltf, sample.bin ({len(blob)} bytes), checker.png")
