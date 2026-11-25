# Assets

Everything here is CC0 1.0 (public domain). CC0 needs no attribution; the origin of every file is listed so it is known.
`scripts/make_collector_assets.py` downloads the sources again and rebuilds `models/` and `textures/` (except `textures/floor_color.jpg`).

## Models (`models/`)

| File | What | Source |
|---|---|---|
| `coin.glb` | "Coin" by Quaternius; geometry unchanged, material rewritten (gold, half metal, a glow of its own) | [poly.pizza](https://poly.pizza/m/7IrL01B97W) |
| `hazard.glb` | "Spiky Ball" by Quaternius; geometry unchanged, materials rewritten (deep red body, dark spikes) | [poly.pizza](https://poly.pizza/m/HEKBGK7iIk) |
| `player.glb` | The glowing orb: a bright core inside a thin glass shell. Made by the script, no outside source | - |

## Textures (`textures/`)

| Files | What | Source |
|---|---|---|
| `floor_color.jpg` | Paving Stones 128, colour map, 1K | [ambientCG](https://ambientcg.com/a/PavingStones128) |
| `floor_normal.jpg`, `floor_roughness.jpg` | the same material's normal map (OpenGL) and roughness map | ambientCG, same link |
| `wall_color.jpg`, `wall_normal.jpg`, `wall_roughness.jpg`, `wall_occlusion.jpg` | Bricks 075 A (stone blocks), colour, normal (OpenGL), roughness and ambient occlusion maps, 1K | [ambientCG](https://ambientcg.com/a/Bricks075A) |

All files are the originals, unchanged. License: https://docs.ambientcg.com/license/ for ambientCG, https://poly.pizza/faq for poly.pizza.
