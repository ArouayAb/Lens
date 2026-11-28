#!/usr/bin/env python3
"""Measures every model of the benchmark (games/bench/assets/models/<name>/<name>.gltf from Poly Haven, games/bench/assets/sketchfab/<slug>/scene.gltf from Sketchfab) and writes the bounds
of each, in the units of the file, as C++ to games/bench/game/ModelBounds.inc, which the benchmark uses to put a model at its real size on the ground (the engine has no query for it).

    python3 tools/measure_bench_models.py

The bounds are those of the meshes with the transforms of the nodes applied, as a box (so a turned model gets a box that is too big: the benchmark only needs the size and the height of the base).
Run it after fetching new models, and commit the file: it is small, and tests check it. Standard library only."""
import json, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(ROOT, "games", "bench", "assets")
OUT = os.path.join(ROOT, "games", "bench", "game", "ModelBounds.inc")
PARTS = os.path.join(ROOT, "games", "bench", "game", "ModelParts.inc")


def mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def local(n):
    if "matrix" in n:
        m = n["matrix"]
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    t, q, s = n.get("translation", [0, 0, 0]), n.get("rotation", [0, 0, 0, 1]), n.get("scale", [1, 1, 1])
    x, y, z, w = q
    r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    m = [[1 if i == j else 0 for j in range(4)] for i in range(4)]
    for i in range(3):
        for j in range(3):
            m[i][j] = r[i][j] * s[j]
        m[i][3] = t[i]
    return m


def bounds(path):
    g = json.load(open(path))
    lo, hi = [1e18] * 3, [-1e18] * 3

    def visit(i, parent):
        n = g["nodes"][i]
        m = mul(parent, local(n))
        if "mesh" in n:
            for p in g["meshes"][n["mesh"]]["primitives"]:
                a = g["accessors"][p["attributes"]["POSITION"]]
                for cx in (0, 1):
                    for cy in (0, 1):
                        for cz in (0, 1):
                            v = [a["max" if cx else "min"][0], a["max" if cy else "min"][1], a["max" if cz else "min"][2]]
                            w = [sum(m[r][c] * v[c] for c in range(3)) + m[r][3] for r in range(3)]
                            for k in range(3):
                                lo[k], hi[k] = min(lo[k], w[k]), max(hi[k], w[k])
        for c in n.get("children", []):
            visit(c, m)

    ident = [[1 if i == j else 0 for j in range(4)] for i in range(4)]
    for r in g["scenes"][g.get("scene", 0)]["nodes"]:
        visit(r, ident)
    return lo, hi


def part_bounds(path):
    """The box of the mesh of each node that has one, in the units of the mesh (the node's own transform not applied: a part is placed by itself), by the name of the node."""
    g = json.load(open(path))
    rows = []
    for i, n in enumerate(g["nodes"]):
        if "mesh" not in n:
            continue
        lo, hi = [1e18] * 3, [-1e18] * 3
        for p in g["meshes"][n["mesh"]]["primitives"]:
            a = g["accessors"][p["attributes"]["POSITION"]]
            for k in range(3):
                lo[k], hi[k] = min(lo[k], a["min"][k]), max(hi[k], a["max"][k])
        rows.append((n.get("name") or f"node_{i}", lo, hi))
    return rows


def main():
    rows = []
    models = os.path.join(ASSETS, "models")
    if os.path.isdir(models):
        for name in sorted(os.listdir(models)):
            f = os.path.join(models, name, name + ".gltf")
            if os.path.exists(f):
                rows.append((name, *bounds(f)))
    sketchfab = os.path.join(ASSETS, "sketchfab")
    if os.path.isdir(sketchfab):
        for name in sorted(os.listdir(sketchfab)):
            f = os.path.join(sketchfab, name, "scene.gltf")
            if os.path.exists(f):
                rows.append((name, *bounds(f)))
    with open(OUT, "w") as f:
        f.write("// Written by tools/measure_bench_models.py: the bounds of every model of the benchmark, in the units of its file. Do not edit.\n")
        f.write("// {name, {minX, minY, minZ, maxX, maxY, maxZ}}\n")
        for name, lo, hi in rows:
            f.write('{"%s", {%s}},\n' % (name, ", ".join(("%.6f" % v) + "f" for v in (*lo, *hi))))
    packs = [i["slug"] for i in json.load(open(os.path.join(ROOT, "tools", "bench_assets.json"))).get("sketchfab", []) if i.get("pack")]
    count = 0
    with open(PARTS, "w") as f:
        f.write("// Written by tools/measure_bench_models.py: the box of every part (every node with a mesh) of the packs of the benchmark, in the units of the mesh. Do not edit.\n")
        f.write("// {pack, part, {minX, minY, minZ, maxX, maxY, maxZ}}\n")
        for slug in packs:
            path = os.path.join(sketchfab, slug, "scene.gltf")
            if not os.path.exists(path):
                continue
            for name, lo, hi in part_bounds(path):
                safe = name.replace("\\", "\\\\").replace('"', '\\"')
                f.write('{"%s", "%s", {%s}},\n' % (slug, safe, ", ".join(("%.6f" % v) + "f" for v in (*lo, *hi))))
                count += 1
    print(f"{len(rows)} models and {count} parts measured -> {OUT}, {PARTS}")


if __name__ == "__main__":
    sys.exit(main())
