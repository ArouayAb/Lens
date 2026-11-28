# Assets

Meshes, textures, materials, models, environments, fonts and sounds live on the GPU (fonts only as bytes on the CPU: see `canvas.md`) and are referred to by **handles** (`MeshHandle`, `TextureHandle`, ...). The rules for how long
they live are written in `lens/assets/Assets.hpp`; this is the short version, and why.

* **Everything you make or load is yours to `release`, one call for each.** Until then it lives as long as the engine.
* **Loading the same file again does not load it again.** `loadTexture("a.png", ...)` twice gives the same handle; it counts two references, so it needs two
  `release` calls. What makes two loads "the same" is the file (as the file system names it, so `./a.png` and `a.png` meet) and what changes the result: the
  colour space and the options of a texture, the intensity of an environment. A texture read as colour and as data is two textures.
* **A material keeps its textures alive, and a model keeps the meshes and materials it made.** So you can release a texture right after making the materials
  that use it, and release a model to give back everything it brought. A texture is never destroyed under a material that shows it.
* **A handle carries a generation.** When an asset is released, its slot may be used for a new asset; the old handle (which has the old generation) finds
  nothing, instead of finding the new asset. The same goes for a handle that was never made and one that belongs to another engine. Looking such a handle up is
  reported (`Lens::lastError()`), or, in the renderer, means "not drawn"; it never crashes.
* **A released asset is destroyed a few frames later.** It leaves its pool at once, but the GPU may still be drawing a frame that uses it, so the memory is kept
  until the frames in flight are over (`AssetsImpl::frameFinished`). Releasing never waits for the GPU.
* **A name belongs to one asset of a kind at a time.** Making a second one with the same name is an error (it used to replace the first silently); the name is
  free again after the release.
* **The engine's own assets are not yours:** the cube, the white and checker materials and the textures behind them cannot be released.
* **What you must not do:** release more often than you made or loaded. Every reference is the same to the engine, so an extra `release` takes one that a
  material or a model holds. The handle of a thing you did not make or load yourself (the texture of a material you loaded) is not yours to release.

**Compressed textures (KTX2, ASTC).** A picture decoded to RGBA is 4 bytes a pixel on the GPU (a third more with its mips): a 2048 by 2048 colour map is 22 MB. `build/lens_texcompress FOLDER` writes a
compressed copy next to every picture (`wall_diff_2k.jpg` gets `wall_diff_2k.ktx2`): ASTC 6x6 blocks for colour (0.44 bytes a pixel) and 4x4 for normals and data (1 byte), with all the mip levels, made in linear
light (normals as vectors). Whenever `loadTexture` (or a glTF model, or `loadTextureAsync`) is asked for a picture that has a `.ktx2` beside it, **the copy is loaded instead**: it is read from the file as it is, with
no decoding, and takes a quarter to an eighth of the memory (a benchmark world: 7.4 GB of textures became under 2 GB). The same blocks are read as colour or as data by what the material asks for, so the file does
not say which. A device that cannot sample the format (ASTC is on Apple GPUs and most phones; desktop GPUs have BC) decodes the picture instead, with a warning. A copy that is damaged is skipped with a warning.
Compress with a release build (the encoder is slow in a debug one); `--quality thorough` is slower and a little sharper. `Rhi::Format` has the formats, `internal/platform/files/Ktx2.*` the file, and
`engine/TextureSource.*` is where the choice between a copy and a picture is made.

**Levels of detail.** A mesh can have coarser versions of itself (`MeshData::lods`: other lists of triangles over the *same vertices*, so a level costs only its indices, each with an `error`, a share of the mesh's
radius). `build/lens_meshlod FOLDER` makes them for glTF models with meshoptimizer (the normals and the uvs are kept as far as it can) and writes `castle.lods` beside `castle.gltf`; the loaders read it with the model.
The renderer draws the **coarsest level whose error covers no more than `graphics.lodPixelError` pixels** (1 by default) at the mesh's distance, per object per frame, for the picture, the depth pass and (with twice
the error) the sun's shadows; objects of one mesh at one level are one draw call. Far things then use far fewer triangles (the benchmark's models: 10.6 million triangles in the full meshes, 2.0 at the coarsest level).
A `.lods` file made for another version of a model (other counts of vertices or indices) is noticed and left out with a warning. Levels change **smoothly**: where the next level's error is within the band above the allowed pixels (from 1.5 times down to 1 times `lodPixelError`) the thing is drawn with both levels, the finer one
dithered away as the coarser one comes in (`lodfade.glsl`: noise from the screen position, the two levels take every pixel once; the depth and velocity pass dither the same pixels, and temporal anti-aliasing averages the
pattern into a soft change). Costs the triangles of both levels for that stretch of distance. Shadows are not cross-faded (they use the nearer level, with twice the pixels of error).

**Loads in the background.** `loadTextureAsync`, `loadModelAsync` and `loadEnvironmentAsync` return a `LoadHandle` (a request, in `AssetLoader`, with its own pool of slots and generations like any other
asset). It is Pending until a worker has read the file and the engine's thread has made the asset; then Ready (`takeX` gives the asset and its one reference to the caller) or Failed (`loadError`). A request
holds the one reference of what it made until it is taken; releasing a request that was not taken releases that reference, and a request released while its file is still being read drops the result with the
last holder of it (the request and the worker's job share it). A file that is loaded already is Ready at once with one more reference, and two requests for one new file make one asset (the second finds the
first's by its key when its turn comes). The rules for the workers are in `threading.md`.

Where this lives in the code: `internal/engine/assets/AssetPool.hpp` (slots, generations, counts, names, keys), `AssetsImpl` (the five pools, the deferred
destruction, the rules above) and `ModelData` (what a model made, so it can give it back).
