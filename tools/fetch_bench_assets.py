#!/usr/bin/env python3
"""Downloads the assets of the benchmark (games/bench) from Poly Haven (CC0) into games/bench/assets/, as listed in tools/bench_assets.json.

    python3 tools/fetch_bench_assets.py [--only models|hdris|textures] [--list]

Files that are there with the right checksum are kept, so it can be run again. Writes games/bench/assets/LICENSES.md (what, from where, which licence).
Only the standard library is used."""
import argparse, hashlib, json, os, sys, urllib.request, urllib.error, concurrent.futures

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "games", "bench", "assets")
API = "https://api.polyhaven.com"
UA = {"User-Agent": "lens-bench-asset-fetch/1.0"}


def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60) as r:
        return json.load(r)


def md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def fetch(url, path, want_md5=None):
    if os.path.exists(path) and (want_md5 is None or md5(path) == want_md5):
        return "kept"
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".part"
    for attempt in range(3):
        try:
            # After a bad download the CDN may hold a truncated copy under the plain address (seen with cannon_01): a different query string gets the right file.
            address = url if attempt == 0 else f"{url}?retry={attempt}"
            with urllib.request.urlopen(urllib.request.Request(address, headers=UA), timeout=120) as r, open(tmp, "wb") as f:
                while True:
                    block = r.read(1 << 20)
                    if not block:
                        break
                    f.write(block)
            if want_md5 is not None and md5(tmp) != want_md5:
                raise IOError("checksum differs")
            os.replace(tmp, path)
            return "downloaded"
        except (urllib.error.URLError, IOError) as e:
            err = e
    raise RuntimeError(f"{url}: {err}")


def jobs_for(kind, res, name):
    """The files of one asset: (url, path, md5)."""
    files = get_json(f"{API}/files/{name}")
    jobs = []
    if kind == "models":
        g = files["gltf"][res]["gltf"]
        base = os.path.join(OUT, "models", name)
        jobs.append((g["url"], os.path.join(base, f"{name}.gltf"), g.get("md5")))
        for rel, f in g.get("include", {}).items():
            jobs.append((f["url"], os.path.join(base, rel), f.get("md5")))
    elif kind == "hdris":
        f = files["hdri"][res]["hdr"]
        jobs.append((f["url"], os.path.join(OUT, "hdris", f"{name}_{res}.hdr"), f.get("md5")))
    else:
        for key, tag in (("Diffuse", "diff"), ("nor_gl", "normal"), ("arm", "arm")):
            f = files[key][res]["jpg"]
            jobs.append((f["url"], os.path.join(OUT, "textures", name, f"{name}_{tag}_{res}.jpg"), f.get("md5")))
    return jobs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", choices=["models", "hdris", "textures"])
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args()
    manifest = json.load(open(os.path.join(ROOT, "tools", "bench_assets.json")))
    wanted = [(kind, res, name) for kind in ("models", "hdris", "textures") if args.only in (None, kind) for res, names in manifest[kind].items() for name in names]
    if args.list:
        for w in wanted:
            print(*w)
        return 0
    info = {}
    for kind in ("models", "hdris", "textures"):
        info.update({(kind, k): v for k, v in get_json(f"{API}/assets?t={kind}").items()})
    failed, lines, total = [], [], 0
    for kind, res, name in wanted:
        meta = info.get((kind, name))
        if meta is None:
            print(f"! {kind}/{name}: not on Poly Haven, skipped")
            failed.append(name)
            continue
        try:
            jobs = jobs_for(kind, res, name)
            with concurrent.futures.ThreadPoolExecutor(6) as pool:
                states = list(pool.map(lambda j: fetch(*j), jobs))
            size = sum(os.path.getsize(j[1]) for j in jobs)
            total += size
            print(f"{kind:9} {name:34} {res} {size / 1e6:8.1f} MB  ({states.count('downloaded')} new)")
            authors = ", ".join(meta.get("authors", {}).keys())
            lines.append(f"| {kind[:-1]} | {name} | {res} | {authors} | CC0 | https://polyhaven.com/a/{name} |")
        except Exception as e:  # keep going: one asset must not stop the rest
            print(f"! {kind}/{name}: {e}")
            failed.append(name)
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "LICENSES.md"), "w") as f:
        f.write("# Assets of the benchmark\n\nAll from Poly Haven (https://polyhaven.com), released under CC0 1.0 (public domain: no attribution needed, thanks to the authors).\n"
                "Written by tools/fetch_bench_assets.py.\n\n| Kind | Name | Resolution | Authors | Licence | Source |\n|---|---|---|---|---|---|\n" + "\n".join(lines) + "\n")
    print(f"\n{total / 1e9:.2f} GB in {OUT}; {len(failed)} failed: {failed}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
