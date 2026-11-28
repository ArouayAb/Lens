#!/usr/bin/env python3
"""Downloads the Sketchfab models of the benchmark (games/bench) into games/bench/assets/sketchfab/<slug>/, as listed under "sketchfab" in tools/bench_assets.json.

    python3 tools/fetch_bench_sketchfab.py [--dry] [--only slug,slug]

Sketchfab lets nobody download without an API token: make a free account, copy the token from Settings > Password & API, and put it alone in ~/.sketchfab_token (or in the environment variable
SKETCHFAB_TOKEN). The token is sent only to api.sketchfab.com and is never printed or written anywhere else. --dry says what each model is and how big its download is, and takes nothing.

The licence, author and address of every model are written to games/bench/assets/sketchfab/LICENSES.md. The models are for personal use on this machine: most are CC-BY (credit the author if you ever show
the benchmark), some CC-BY-NC (not for commercial use) or Sketchfab's standard licence (personal use): none may be uploaded, which is why games/bench/assets is not in the repository. Models whose licence
forbids changes (no derivatives) are refused. Standard library only. Models that are already there are kept."""
import argparse, io, json, os, sys, time, urllib.error, urllib.request, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "games", "bench", "assets", "sketchfab")
API = "https://api.sketchfab.com/v3"


def token():
    t = os.environ.get("SKETCHFAB_TOKEN", "").strip()
    if not t:
        path = os.path.expanduser("~/.sketchfab_token")
        if os.path.exists(path):
            t = open(path).read().strip()
    if not t:
        sys.exit("No Sketchfab token: put it in ~/.sketchfab_token or SKETCHFAB_TOKEN (see the top of this file).")
    return t


def call(url, tok):
    """One API call. Sketchfab limits how fast a token may ask (HTTP 429): wait as long as it says, and ask again."""
    req = urllib.request.Request(url, headers={"Authorization": "Token " + tok, "User-Agent": "lens-bench-fetch/1.0"})
    for attempt in range(6):
        try:
            with urllib.request.urlopen(req, timeout=120) as r:
                return json.load(r)
        except urllib.error.HTTPError as e:
            if e.code != 429 or attempt == 5:
                raise
            wait = int(e.headers.get("Retry-After", "0") or 0) or 20 * (attempt + 1)
            print(f"  (the rate limit: waiting {wait} s)")
            time.sleep(wait)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--only", help="slugs separated by commas")
    args = ap.parse_args()
    tok = token()
    items = json.load(open(os.path.join(ROOT, "tools", "bench_assets.json")))["sketchfab"]
    if args.only:
        wanted = set(args.only.split(","))
        items = [i for i in items if i["slug"] in wanted]
    rows, total, failed = [], 0, []
    for item in items:
        uid, slug = item["uid"], item["slug"]
        try:
            meta = call(f"{API}/models/{uid}", tok)
            licence = (meta.get("license") or {}).get("label", "")
            if not licence or "NoDerivatives" in licence:
                print(f"! {slug}: licence '{licence}' is refused")
                failed.append(slug)
                continue
            folder = os.path.join(OUT, slug)
            have = os.path.exists(os.path.join(folder, "scene.gltf"))
            archive = ((meta.get("archives") or {}).get("gltf") or {})
            size = archive.get("size") or 0
            gltf = {}
            if not args.dry and not have:  # the download address is asked for only when it is needed: each ask counts against the limit
                time.sleep(2)
                gltf = (call(f"{API}/models/{uid}/download", tok).get("gltf")) or {}
                if not gltf.get("url"):
                    print(f"! {slug}: no glTF download")
                    failed.append(slug)
                    continue
                size = gltf.get("size", size)
            print(f"{slug:28} {meta['faceCount']:7} faces  {size / 1e6:7.1f} MB  {licence[:34]:34} {'(there)' if have else ''}")
            author = (meta.get("user") or {}).get("displayName", "unknown")
            rows.append(f"| {slug} | {meta['name']} | {author} | {licence} | {meta.get('viewerUrl', '')} | {item.get('role', '')} |")
            total += size
            if args.dry or have:
                continue
            req = urllib.request.Request(gltf["url"], headers={"User-Agent": "lens-bench-fetch/1.0"})  # a signed address: no token
            with urllib.request.urlopen(req, timeout=600) as r:
                data = r.read()
            os.makedirs(folder, exist_ok=True)
            with zipfile.ZipFile(io.BytesIO(data)) as z:
                z.extractall(folder)
        except (urllib.error.URLError, zipfile.BadZipFile, KeyError) as e:
            print(f"! {slug}: {e}")
            failed.append(slug)
    print(f"\n{total / 1e6:.0f} MB in all; {len(failed)} failed: {failed}")
    if not args.dry:
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, "LICENSES.md"), "w") as f:
            f.write("# Sketchfab models of the benchmark\n\nFor personal use on this machine, not to be uploaded or redistributed. Credit the authors if the benchmark is ever shown.\n"
                    "Written by tools/fetch_bench_sketchfab.py.\n\n| Folder | Name | Author | Licence | Source | Used as |\n|---|---|---|---|---|---|\n" + "\n".join(rows) + "\n")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
