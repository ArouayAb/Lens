#!/usr/bin/env python3
"""Builds the game assets of Collector in games/collector/assets/ (models/, textures/ and sounds/).

What comes from where (all CC0, see games/collector/assets/LICENSE.md):
  coin.glb     "Coin" by Quaternius, downloaded from poly.pizza, with its material changed (more metal, a glow of its own)
  hazard.glb   "Spiky Ball" by Quaternius, downloaded from poly.pizza, with a red glow on its spikes
  player.glb   made here: a glowing core inside a thin glass shell (a "dot of light")
  textures/wall_*.jpg  "Stone wall" (Bricks075A) from ambientCG: colour, normal (OpenGL), roughness, ambient occlusion
  textures/floor_*.jpg the normal (OpenGL) and roughness maps that go with floor.jpg (Paving Stones 128, ambientCG)
  sounds/*.ogg  chosen from three CC0 packs by Kenney (Interface Sounds, Impact Sounds, Music Jingles) and one CC0 track from OpenGameArt, copied unchanged

The geometry of the downloaded models is not touched; only the material part of the .glb is rewritten, because the originals are plain
colours and the engine now supports real materials. The materials say what the game needs: coins that stay readable without an environment
to reflect (a little glow), hazards that look dangerous in the dark.

Needs `curl` and `unzip`. Run:  python3 tools/make_collector_assets.py
"""
import json
import math
import os
import re
import shutil
import struct
import subprocess
import tempfile

ROOT = os.path.join(os.path.dirname(__file__), "..", "games", "collector", "assets")
MODELS = os.path.join(ROOT, "models")
TEXTURES = os.path.join(ROOT, "textures")
SOUNDS = os.path.join(ROOT, "sounds")

# poly.pizza model pages (the .glb link is found on the page), and the ambientCG material.
POLY = {
    "coin": "https://poly.pizza/m/7IrL01B97W",
    "hazard": "https://poly.pizza/m/HEKBGK7iIk",
}
AMBIENTCG = "https://ambientcg.com/get?file={name}_1K-JPG.zip"


# Kenney's packs: the page of a pack gives a signed download link for the pack's id (hex of "assets/<name>"). The site answers a plain curl with "403", so the
# calls say they are a browser and which page they come from, as the "Continue without donating" button of the page does.
KENNEY_PAGE = "https://kenney.nl/assets/{pack}"
KENNEY_LINK = "https://kenney.nl/download-link/{id}"
BROWSER = "Mozilla/5.0"
# The track of the music: "Another space background track" by yd (CC0), a loop.
MUSIC_FILE = "https://opengameart.org/sites/default/files/ObservingTheStar.ogg"
# What the game plays, and which file of which pack it is.
SOUNDS_FROM = (
    ("coin.ogg", "interface-sounds", "confirmation_002.ogg"),
    ("hit.ogg", "impact-sounds", "impactPunch_medium_000.ogg"),
    ("crate.ogg", "impact-sounds", "impactWood_medium_000.ogg"),
    ("win.ogg", "music-jingles", "Pizzicato jingles/jingles_PIZZI09.ogg"),
    ("lose.ogg", "music-jingles", "Steel jingles/jingles_STEEL03.ogg"),
)


def download(url, path):
    subprocess.run(["curl", "-sfL", "-m", "60", "-o", path, url], check=True)


def kenney_pack(pack, directory):
    """Downloads and unpacks a Kenney pack into `directory`, and returns the folder that holds its Audio folder."""
    pack_id = ("assets/" + pack).encode().hex()
    headers = ["-A", BROWSER, "-H", "Referer: " + KENNEY_PAGE.format(pack=pack)]
    link = subprocess.run(["curl", "-sfL", "-m", "30", *headers, KENNEY_LINK.format(id=pack_id)], check=True, capture_output=True, text=True).stdout
    url = json.loads(link)["url"]
    archive = os.path.join(directory, pack + ".zip")
    subprocess.run(["curl", "-sfL", "-m", "120", *headers, "-o", archive, url], check=True)
    subprocess.run(["unzip", "-oq", archive, "-d", os.path.join(directory, pack)], check=True)
    return os.path.join(directory, pack)


def poly_glb(page_url, directory):
    page = os.path.join(directory, "page.html")
    download(page_url, page)
    html = open(page, encoding="utf-8", errors="replace").read()
    link = re.search(r"https://static\.poly\.pizza/[A-Za-z0-9_-]+\.glb", html)
    if link is None:
        raise RuntimeError("no .glb link on " + page_url)
    path = os.path.join(directory, "model.glb")
    download(link.group(0), path)
    return path


# --- .glb reading and writing -------------------------------------------------------------------------------------

def read_glb(path):
    data = open(path, "rb").read()
    assert data[:4] == b"glTF"
    json_length = struct.unpack("<I", data[12:16])[0]
    document = json.loads(data[20:20 + json_length])
    bin_start = 20 + json_length
    binary = b""
    if bin_start < len(data):
        bin_length = struct.unpack("<I", data[bin_start:bin_start + 4])[0]
        binary = data[bin_start + 8:bin_start + 8 + bin_length]
    return document, binary


def write_glb(path, document, binary):
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    binary += b"\0" * (-len(binary) % 4)
    total = 12 + 8 + len(text) + (8 + len(binary) if binary else 0)
    with open(path, "wb") as out:
        out.write(b"glTF" + struct.pack("<II", 2, total))
        out.write(struct.pack("<I", len(text)) + b"JSON" + text)
        if binary:
            out.write(struct.pack("<I", len(binary)) + b"BIN\0" + binary)


def material(base, metallic, roughness, emissive=None, strength=None, alpha="OPAQUE", double_sided=False, name="material"):
    result = {
        "name": name,
        "pbrMetallicRoughness": {"baseColorFactor": base, "metallicFactor": metallic, "roughnessFactor": roughness},
        "alphaMode": alpha,
    }
    if emissive:
        result["emissiveFactor"] = emissive
    if strength:
        result["extensions"] = {"KHR_materials_emissive_strength": {"emissiveStrength": strength}}
    if double_sided:
        result["doubleSided"] = True
    return result


def use_emissive_strength(document):
    document["extensionsUsed"] = sorted(set(document.get("extensionsUsed", [])) | {"KHR_materials_emissive_strength"})


# --- The coin and the hazard: downloaded geometry, our materials ---------------------------------------------------------

def make_coin(source, out):
    document, binary = read_glb(source)
    # Gold. Half metal, because a full metal is dark until the engine can reflect an environment; the glow keeps it readable.
    document["materials"] = [material([0.80, 0.55, 0.10, 1.0], 0.6, 0.3, emissive=[1.0, 0.62, 0.06], strength=0.35, name="Gold")]
    use_emissive_strength(document)
    write_glb(out, document, binary)


def make_hazard(source, out):
    document, binary = read_glb(source)
    # The model has three materials: the round body, the spikes and rings, and the inner parts. The body glows a deep red, the rest is dark
    # metal with a faint red glow, so the spikes stay readable against it.
    document["materials"] = [
        material([0.45, 0.02, 0.03, 1.0], 0.2, 0.4, emissive=[1.0, 0.05, 0.06], strength=0.6, name="Body"),
        material([0.10, 0.10, 0.11, 1.0], 0.8, 0.45, emissive=[0.35, 0.02, 0.03], strength=0.5, name="Spikes"),
        material([0.06, 0.06, 0.07, 1.0], 0.8, 0.5, name="Core"),
    ]
    use_emissive_strength(document)
    write_glb(out, document, binary)


# --- The player: a dot of light -----------------------------------------------------------------------------------------

def sphere(radius, segments=32, rings=16):
    positions, normals, uvs, indices = [], [], [], []
    for ring in range(rings + 1):
        v = ring / rings
        polar = math.pi * v
        for segment in range(segments + 1):
            u = segment / segments
            around = 2 * math.pi * u
            n = (math.sin(polar) * math.cos(around), math.cos(polar), math.sin(polar) * math.sin(around))
            positions.append(tuple(c * radius for c in n))
            normals.append(n)
            uvs.append((u, v))
    row = segments + 1
    for ring in range(rings):
        for segment in range(segments):
            a = ring * row + segment
            b = a + row
            indices += [a, a + 1, b, a + 1, b + 1, b]
    return positions, normals, uvs, indices


def make_player(out):
    binary = bytearray()
    views, accessors, primitives = [], [], []

    def add(data, fmt, component_type, kind, count, target, bounds=False, values=None):
        raw = b"".join(struct.pack(fmt, *item) if isinstance(item, tuple) else struct.pack(fmt, item) for item in data)
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(raw), "target": target})
        binary.extend(raw)
        binary.extend(b"\0" * (-len(binary) % 4))
        accessor = {"bufferView": len(views) - 1, "componentType": component_type, "count": count, "type": kind}
        if bounds:
            accessor["min"] = [min(p[i] for p in data) for i in range(3)]
            accessor["max"] = [max(p[i] for p in data) for i in range(3)]
        accessors.append(accessor)
        return len(accessors) - 1

    for radius, material_index in ((0.16, 0), (0.30, 1)):  # the core, and the shell around it
        positions, normals, uvs, indices = sphere(radius)
        primitives.append({
            "attributes": {
                "POSITION": add(positions, "<3f", 5126, "VEC3", len(positions), 34962, bounds=True),
                "NORMAL": add(normals, "<3f", 5126, "VEC3", len(normals), 34962),
                "TEXCOORD_0": add(uvs, "<2f", 5126, "VEC2", len(uvs), 34962),
            },
            "indices": add(indices, "<I", 5125, "SCALAR", len(indices), 34963),
            "material": material_index,
        })

    document = {
        "asset": {"version": "2.0", "generator": "Lens tools/make_collector_assets.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": "Orb", "mesh": 0}],
        "meshes": [{"name": "Orb", "primitives": primitives}],
        "materials": [
            # A bright core: its own light, far brighter than the screen can show (the engine has no bloom yet, so it simply saturates).
            material([0.9, 1.0, 1.0, 1.0], 0.0, 0.3, emissive=[0.55, 0.9, 1.0], strength=3.0, name="Core"),
            # A thin glass shell: mostly clear, a little reflective, double-sided so the inside shows through.
            material([0.6, 0.9, 1.0, 0.22], 0.0, 0.08, alpha="BLEND", double_sided=True, name="Shell"),
        ],
        "extensionsUsed": ["KHR_materials_emissive_strength"],
        "buffers": [{"byteLength": len(binary)}], "bufferViews": views, "accessors": accessors,
    }
    write_glb(out, document, bytes(binary))


def make_sounds():
    os.makedirs(SOUNDS, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        packs = {}
        for target, pack, member in SOUNDS_FROM:
            if pack not in packs:
                packs[pack] = kenney_pack(pack, temp)
            shutil.copyfile(os.path.join(packs[pack], "Audio", member), os.path.join(SOUNDS, target))
        subprocess.run(["curl", "-sfL", "-m", "120", "-A", BROWSER, "-o", os.path.join(SOUNDS, "music.ogg"), MUSIC_FILE], check=True)


def main():
    os.makedirs(MODELS, exist_ok=True)
    os.makedirs(TEXTURES, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        for name, maker in (("coin", make_coin), ("hazard", make_hazard)):
            directory = os.path.join(temp, name)
            os.makedirs(directory)
            maker(poly_glb(POLY[name], directory), os.path.join(MODELS, name + ".glb"))

        # name of the ambientCG material, what we call it, and which of its maps we keep
        for material_name, short, maps in (("Bricks075A", "wall", ("Color", "NormalGL", "Roughness", "AmbientOcclusion")),
                                           ("PavingStones128", "floor", ("NormalGL", "Roughness"))):
            archive = os.path.join(temp, short + ".zip")
            download(AMBIENTCG.format(name=material_name), archive)
            subprocess.run(["unzip", "-oq", archive, "-d", os.path.join(temp, short)], check=True)
            names = {"Color": "color", "NormalGL": "normal", "Roughness": "roughness", "AmbientOcclusion": "occlusion"}
            for kept in maps:
                shutil.copyfile(os.path.join(temp, short, f"{material_name}_1K-JPG_{kept}.jpg"), os.path.join(TEXTURES, f"{short}_{names[kept]}.jpg"))
    make_player(os.path.join(MODELS, "player.glb"))
    make_sounds()
    print("written to", os.path.abspath(ROOT))


if __name__ == "__main__":
    main()
