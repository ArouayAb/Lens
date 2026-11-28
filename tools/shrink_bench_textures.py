#!/usr/bin/env python3
"""Caps the size of the pictures of the Sketchfab models of the benchmark (games/bench/assets/sketchfab/*/textures), in place, with macOS's `sips`.

    python3 tools/shrink_bench_textures.py [--cap 2048] [--hero slug=4096]

The engine decodes every texture to 8 bits a channel with all its mip levels and cannot shrink one on loading (docs/benchmark.md, finding 5): an 8192 by 8192 picture is 357 MB of GPU memory, and
the ruin alone has fifteen. A picture over the cap is scaled down (its longest side becomes the cap); the ones under are left. Run it again after fetching more: what is small enough is not touched.
Each model has its own cap in tools/bench_assets.json ("cap"; --cap is for the ones that have none, --hero overrides)."""
import argparse, json, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKETCHFAB = os.path.join(ROOT, "games", "bench", "assets", "sketchfab")


def size(path):
    out = subprocess.run(["sips", "-g", "pixelWidth", "-g", "pixelHeight", path], capture_output=True, text=True).stdout.split()
    try:
        return int(out[out.index("pixelWidth:") + 1]), int(out[out.index("pixelHeight:") + 1])
    except (ValueError, IndexError):
        return 0, 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cap", type=int, default=2048)
    ap.add_argument("--hero", default="", help="slug=cap,slug=cap, besides the caps of tools/bench_assets.json")
    args = ap.parse_args()
    heroes = {i["slug"]: int(i["cap"]) for i in json.load(open(os.path.join(ROOT, "tools", "bench_assets.json")))["sketchfab"] if "cap" in i}  # the manifest says each model's cap
    heroes.update({k: int(v) for k, v in (p.split("=") for p in args.hero.split(",") if p)})
    changed, saved = 0, 0
    for slug in sorted(os.listdir(SKETCHFAB)):
        folder = os.path.join(SKETCHFAB, slug, "textures")
        if not os.path.isdir(folder):
            continue
        cap = heroes.get(slug, args.cap)
        for name in sorted(os.listdir(folder)):
            path = os.path.join(folder, name)
            w, h = size(path)
            if max(w, h) <= cap:
                continue
            before = os.path.getsize(path)
            subprocess.run(["sips", "-Z", str(cap), path], capture_output=True, check=True)
            saved += before - os.path.getsize(path)
            changed += 1
            print(f"{slug}/{name}: {w}x{h} -> {cap}")
    print(f"{changed} pictures scaled down; {saved / 1e6:.0f} MB less on disk")


if __name__ == "__main__":
    sys.exit(main())
