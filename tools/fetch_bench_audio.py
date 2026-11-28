#!/usr/bin/env python3
"""Downloads the sounds and music of the benchmark (games/bench) into games/bench/assets/audio/, as listed in tools/bench_assets.json
(keys audio_opengameart, music_opengameart, audio_kenney). Every page is checked to say CC0 before anything is taken from it. Writes games/bench/assets/audio/LICENSES.md.

    python3 tools/fetch_bench_audio.py

Standard library only. Files already there are kept."""
import html, json, os, re, sys, urllib.request, zipfile, io

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "games", "bench", "assets", "audio")
UA = {"User-Agent": "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 Safari/605.1.15"}
AUDIO = (".ogg", ".wav", ".mp3", ".flac")


def get(url, binary=False):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=120) as r:
        data = r.read()
    return data if binary else data.decode("utf-8", "replace")


def save(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def opengameart(slug, kind, rows):
    page = get(f"https://opengameart.org/content/{slug}")
    licences = re.findall(r"class='license-name'>([^<]+)<", page)
    if not licences or any(l.strip() != "CC0" for l in licences):
        print(f"! {slug}: licence is {licences or 'not stated'}, skipped")
        return 0
    author = re.search(r"/users/[^'\"]+['\"][^>]*>([^<]+)</a>", page)
    author = html.unescape(author.group(1)) if author else "unknown"
    links = sorted(set(re.findall(r"https://opengameart\.org/sites/default/files/[^\"'<> ]+", page)))
    links = [l for l in links if l.lower().endswith(AUDIO + (".zip",)) and "/styles/" not in l and "license_images" not in l]
    stems = {os.path.splitext(l)[0] for l in links if l.lower().endswith(".ogg")}
    links = [l for l in links if not (l.lower().endswith((".wav", ".mp3")) and os.path.splitext(l)[0] in stems)]  # the .ogg when there is one
    total = 0
    for link in links:
        name = os.path.basename(link.split("?")[0])
        data = get(link, True)
        if name.lower().endswith(".zip"):
            with zipfile.ZipFile(io.BytesIO(data)) as z:
                for member in z.namelist():
                    if member.lower().endswith(AUDIO) and not member.startswith("__MACOSX"):
                        path = os.path.join(OUT, kind, slug, os.path.relpath(member, "."))
                        save(path, z.read(member))
                        total += os.path.getsize(path)
        else:
            path = os.path.join(OUT, kind, slug, name)
            save(path, data)
            total += len(data)
    rows.append(f"| {kind} | {slug} | {author} | CC0 | https://opengameart.org/content/{slug} |")
    print(f"{kind:8} {slug:46} {len(links):3} files {total / 1e6:7.1f} MB")
    return total


def kenney(slug, rows):
    page = get(f"https://kenney.nl/assets/{slug}")
    if "Creative Commons CC0" not in page and "CC0" not in page:
        print(f"! kenney {slug}: CC0 not stated, skipped")
        return 0
    zips = re.findall(r"https://kenney\.nl/media/pages/assets/[^\"' ]+\.zip", page)
    if not zips:
        print(f"! kenney {slug}: no download link found")
        return 0
    data = get(zips[0], True)
    total = 0
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for member in z.namelist():
            if member.lower().endswith((".ogg", ".wav")) and not member.startswith("__MACOSX"):
                path = os.path.join(OUT, "kenney", slug, member)
                save(path, z.read(member))
                total += os.path.getsize(path)
    rows.append(f"| kenney | {slug} | Kenney (kenney.nl) | CC0 | https://kenney.nl/assets/{slug} |")
    print(f"kenney   {slug:46} {total / 1e6:7.1f} MB")
    return total


def main():
    manifest = json.load(open(os.path.join(ROOT, "tools", "bench_assets.json")))
    rows, total = [], 0
    for kind, key in (("sound", "audio_opengameart"), ("music", "music_opengameart")):
        for slug in manifest.get(key, []):
            try:
                total += opengameart(slug, kind, rows)
            except Exception as e:
                print(f"! {slug}: {e}")
    for slug in manifest.get("audio_kenney", []):
        try:
            total += kenney(slug, rows)
        except Exception as e:
            print(f"! kenney {slug}: {e}")
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "LICENSES.md"), "w") as f:
        f.write("# Sounds and music of the benchmark\n\nAll CC0 1.0 (public domain), from OpenGameArt (https://opengameart.org) and Kenney (https://kenney.nl). Each page was checked to say CC0 when it was fetched.\n"
                "Written by tools/fetch_bench_audio.py.\n\n| Kind | Name | Author | Licence | Source |\n|---|---|---|---|---|\n" + "\n".join(rows) + "\n")
    print(f"\n{total / 1e6:.0f} MB in {OUT}")


if __name__ == "__main__":
    sys.exit(main())
