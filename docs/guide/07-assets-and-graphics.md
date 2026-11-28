# 7. Assets, materials and lighting

**Assets** are the things your game loads or makes and then refers to: meshes, textures, materials, models, environments (skies), fonts and sounds (sounds are in
[chapter 10](10-audio.md)). They live in the engine, mostly on the GPU, and you refer to them with small **handles**. All of it is `engine->assets()` (in an entity: `assets()`).

## The rules, short

* **A handle is a copyable value.** `MeshHandle`, `TextureHandle`, `MaterialHandle`, `ModelHandle`, `EnvironmentHandle`, `FontHandle`, `SoundHandle`. Store them in your classes.
  `handle.valid()` says that it was set; whether it still refers to something is the engine's to say.
* **What you make or load, you `release`**: one call per make or load. Until then it lives as long as the engine.
* **Loading the same file again does not load it again.** `loadTexture("a.png", ...)` twice gives the same handle and counts two references, so it needs two `release` calls. "The same"
  means the same file (as the file system names it, so `./a.png` and `a.png` meet) and the same options (colour space, texture options, intensity).
* **A material keeps its textures alive, and a model keeps its meshes and materials.** So release a texture right after making the materials that use it, and release a model to give back
  everything it brought. A texture is never destroyed under a material that shows it.
* **A stale handle is safe.** A released handle, one never made, or one from another engine, finds nothing: the call fails with `lastError()` set, or in the renderer the thing is simply
  not drawn. It never crashes and is never mistaken for another asset.
* **Release is lazy.** A released asset leaves its pool at once, but the memory is freed a few frames later, when the GPU is done with it. Releasing never waits for the GPU.
* **A name belongs to one asset of a kind at a time.** Naming a second mesh the same as the first fails. The name is free after the release.
* **The engine's own assets are not yours**: the cube, the `white` and `checker` materials. They cannot be released.
* **Do not release more often than you made or loaded.** An extra `release` takes a reference that a material or model holds. Likewise the texture of a material you loaded is not yours to release.
* A failing call returns an invalid handle or `false`; `Lens::lastError()` says why.

```cpp
Lens::Assets& assets = engine->assets();
Lens::MaterialHandle wood = assets.loadMaterial("textures/wood.png", "wood");
if (!wood.valid()) throw Lens::Error(Lens::lastError());
// ... use it ...
assets.release(wood);          // when you are done, once
```

## Built in

```cpp
assets.cube();                 // a cube mesh, 1 x 1 x 1, centred on the origin
assets.whiteMaterial();        // plain white (what a mesh without a material uses)
assets.checkerMaterial();      // a checkerboard
```

## Meshes

A mesh is vertices and triangles.

```cpp
Lens::MeshData data = Lens::makeSphere(0.5f);                    // or fill it yourself
Lens::MeshHandle ball = assets.createMesh(data, "ball");         // the name is optional; a named mesh can be found again with findMesh and used by scene files
```

A `Vertex` is a `position`, a `normal` (the direction the surface faces: used for lighting), a `uv` (the place in the texture, 0 to 1 on both axes) and a `tangent` (for normal maps).
`indices` lists the vertices three at a time; triangles are **counter-clockwise** when seen from the front, and the back of a triangle is not drawn (unless its material is `doubleSided`), so a mesh with the wrong winding looks inside out or invisible. The engine makes tangents when a mesh has none.

Give an entity a mesh with `scene.create("Ball").setMesh(ball, material)`, or `scene.setMesh(entity, mesh, material)`. An entity without a material uses the white one.

## Textures

```cpp
Lens::TextureOptions options;
options.mipmaps = true;                                  // smaller copies so distant textures do not shimmer (default: on)
options.filter = Lens::TextureFilter::Nearest;           // hard pixels, for pixel art (default: Linear)
options.wrapU = options.wrapV = Lens::TextureWrap::Clamp;   // Repeat (default), Clamp or Mirror: what happens outside 0..1
options.anisotropy = 8.0f;                               // sharpness at grazing angles; 1 turns it off, the GPU limits it (usually 16)

Lens::TextureHandle t = assets.loadTexture("textures/heart.png", Lens::ColorSpace::Srgb, "heart", options);   // PNG, JPEG, ...
Lens::TextureHandle u = assets.createTexture(width, height, rgbaPixels, Lens::ColorSpace::Srgb, "generated", options);   // 4 bytes a pixel
```

**Colour space** says what the numbers in a picture mean. A picture you *look at* (a photo, a painted texture) is **sRGB**. A picture that holds *data* (normals, roughness, metallic,
occlusion) must be **Linear**, or its values come out wrong. A texture read as colour and as data is two textures. Materials pick the right one for you when you use `MaterialDesc`.

A global ceiling for anisotropy is a setting (`graphics.anisotropy`).

## Materials

A material says how a surface looks. Three ways to make one:

```cpp
// 1. From a picture file, the simple way: sRGB, rough, not metallic.
Lens::MaterialHandle wood = assets.loadMaterial("textures/wood.png", "wood");

// 2. From pixels you made.
Lens::MaterialHandle gen = assets.createMaterial(Lens::makeCheckerboard(64, 4), "generated");

// 3. Fully described: physically based (the way glTF does it).
Lens::MaterialDesc gold;
gold.baseColor = Lens::Color{1.0f, 0.77f, 0.34f};
gold.metallic = 1.0f;
gold.roughness = 0.25f;
Lens::MaterialHandle goldMaterial = assets.createMaterial(gold, "gold");
```

`MaterialDesc` fields (all optional, with sensible defaults):

| Field | Meaning |
|---|---|
| `baseColorTexture`, `baseColor` | the colour of the surface (for metals, the colour of the reflection). Picture and factor are multiplied. Without a picture, the surface is just `baseColor`. |
| `metallic`, `roughness` | `0` plastic/wood/stone ... `1` bare metal; `0` mirror ... `1` chalk. Out-of-range values are brought into range. |
| `metallicRoughnessTexture` | a picture: roughness in **green**, metallic in **blue** (glTF) |
| `normalTexture`, `normalScale` | fake bumps: a picture of surface directions, and how strong they are |
| `emissiveTexture`, `emissive` | light the surface gives off by itself (a lamp, a screen); not affected by lights |
| `occlusionTexture`, `occlusionStrength` | baked darkness in creases (red channel); 0 ignores it, 1 fully uses it |
| `alphaMode`, `alphaCutoff` | `Opaque` ignores alpha; `Mask` cuts out pixels with alpha below the cutoff (leaves, fences); `Blend` mixes with what is behind (glass), drawn after opaque things, far to near |
| `doubleSided` | draw the back of the triangles too (leaves, paper, anything open) |

A texture handle that is not from these assets makes `createMaterial` fail. After you made a material from textures you loaded, you can release the textures (the material holds them).

## Models (glTF)

```cpp
Lens::ModelHandle tree = assets.loadModel("models/tree.gltf");        // .gltf with its files beside it, or one .glb
std::vector<Lens::EntityId> parts = engine->scene().instantiate(assets, tree, {.position = {0, 0, -3}});
assets.modelPartCount(tree);       // meshes in the model
assets.modelEntityCount(tree);     // how many entities instantiate makes: the root, each node, and one more for every extra mesh of a node
assets.modelPart(tree, 0);         // name, mesh, material and placement of one part
assets.release(tree);              // gives back everything the model made (entities already placed keep what they need until destroyed)
```

glTF 2.0 is the format to use: export it from Blender or any modeller. Meshes, PBR materials (including the normal, emissive and occlusion maps) and the node hierarchy are kept.
See [Scenes](04-scenes.md#models) for how a model becomes entities.

## Loading without stopping the game

A big picture or model takes tens of milliseconds to read and decode, and the game stops for that long (one long frame, a visible hitch). A texture, a model or an environment can load **in the
background** instead:

```cpp
Lens::LoadHandle request = assets.loadModelAsync("levels/two.glb");   // returns at once
// ... the game goes on; every frame, or when you like:
if (assets.loadState(request) == Lens::LoadState::Ready) {
    Lens::ModelHandle level = assets.takeModel(request);               // the model, and its reference: you release it as always
    assets.release(request);                                           // the request is spent
    engine->scene().instantiate(assets, level);
} else if (assets.loadState(request) == Lens::LoadState::Failed) {
    std::clog << assets.loadError(request) << '\n';                    // names the file and says why
    assets.release(request);
}
```

The file is read and decoded on the engine's worker threads; the asset is then made on the GPU by the engine's frame, a few milliseconds of it at most in each, in the order you asked.
`loadTextureAsync` and `loadEnvironmentAsync` work the same way (`takeTexture`, `takeEnvironment`). Loading a file that was loaded already is ready at once. A request you release before taking
its result gives the asset back (nothing leaks). `settings().performance.threads = 1` has the engine's own thread do the reading, a little each frame: slower to arrive, the same result.
`assets.pendingLoads()` says how many are not done. A 4096 by 4096 picture: **37 ms stall** with `loadTexture`, **0.1 ms** in the frame that makes it with `loadTextureAsync`
(the decoding is on a worker; the upload to the GPU of a picture that big, which this number does not include, is the part that still takes a frame's time).

## Fog

```cpp
Lens::Fog fog;
fog.color = {0.7f, 0.78f, 0.88f};   // linear light: make it the colour of the horizon (the sky is not fogged)
fog.density = 0.02f;                // per metre; 0 is no fog. 0.01 is a haze, 0.05 a thick fog
fog.start = 5.0f;                   // none nearer than this
fog.heightFalloff = 0.1f;           // thicker low, thinner high (0: the same at every height)
scene.setFog(fog);
```

A thing `d` metres from the camera keeps `exp(-(density * (d - start))^2)` of its own colour and the rest is the fog's. Meshes, glass and particles are fogged (particles fade into it); the sky and the
debug lines are not. With a height falloff the height is taken at the middle of the way from the camera to the thing, which is an approximation (a valley fills with mist and the hills above it are clear).

## Particles

A `ParticleEmitter` on an entity makes a stream of small dots from where the entity is: fire, smoke, sparks, rain, magic. The engine makes them, moves them, and draws them facing the camera, in one draw call
for each emitter. They are made in the world, so they stay where they were made when the entity moves.

```cpp
Lens::ParticleEmitter fire;                       // the defaults are a small flame
fire.rate = 300;                                  // particles a second
fire.acceleration = {0, 2, 0};                    // they rise
fire.colorStart = {3.0f, 1.5f, 0.4f, 1.0f};       // brighter than 1 glows with graphics.bloom
scene.create("Torch").setParticleEmitter(fire);   // at the entity's place, going along its up (+Y)
```

`duration` makes a burst (a high `rate` for a short time). `blend` is `Additive` (light adds: fire, sparks; no sorting) or `Alpha` (smoke; sorted far to near within the emitter). `seed` makes the same
particles every run. An emitter holds at most `maxParticles` (100,000) alive. Particles are tested against the depth of the scene (hidden behind a wall) and do not write depth, so they are not lit and cast no shadows.

## Fonts

```cpp
Lens::FontHandle font = assets.loadFont("fonts/Mine.ttf");     // any TrueType file
engine->canvas().text({20, 20}, "Hello", {.font = font, .size = 32});
```

Without a font, text uses the engine's own (Roboto Mono). Characters from space to `~` (plain ASCII) are drawn. See [chapter 11](11-canvas.md).

## Environments (the sky)

An environment lights the scene from all around, is reflected by shiny things (metals above all, which have nothing else to show) and is drawn as the background. It is opt-in.

```cpp
Lens::SkyDesc sky;                                  // a gradient: all colours are linear light and may be brighter than 1
sky.zenith  = {0.25f, 0.45f, 0.85f};                // straight up
sky.horizon = {0.75f, 0.85f, 0.95f};                // all around at eye level
sky.ground  = {0.25f, 0.22f, 0.2f};                 // below the horizon
sky.sunDirection = {-0.5f, -1.0f, -0.3f};           // the way the sun's light travels; the glow is on the opposite side
sky.sunGlowStrength = 0.5f;                         // a soft haze around the sun (the sun itself is the directional light)
Lens::EnvironmentHandle env = assets.createSkyEnvironment(sky, "day");

// or a picture of the whole sky: an equirectangular Radiance .hdr (twice as wide as high), with a multiplier for its light
Lens::EnvironmentHandle hdr = assets.loadEnvironment("skies/studio.hdr", /*intensity=*/1.0f);

engine->scene().setEnvironment(env);                 // an invalid handle takes it away again
```

The setting `graphics.environment` turns every environment off and on (for comparing and for slow machines).

## Lighting

Lighting has five sources, which add up:

| Source | Set with | Notes |
|---|---|---|
| **Sun** (`DirectionalLight`) | `scene.create("Sun").setLight({.direction = ..., .color = ..., .intensity = 0.75f})` | one direction everywhere; only the direction matters, not the entity's position. The scene uses the **first** directional light. It casts shadows. |
| **Point lights** (`PointLight`) | `setPointLight({.color, .intensity = 4, .radius = 8})` | shine in all directions from the entity's place (its **world** place), fade to nothing at `radius`. **At most 16** are drawn at once (the closest to the camera). |
| **Spot** (`SpotLight`) | `scene.create("Torch").setSpotLight({.intensity = 12, .radius = 20, .innerAngle = 15, .outerAngle = 30})` | a cone along the entity's forward direction (turn the entity to aim it); shares the 128 lights with the point lights; casts no shadows yet |
| **Light probes** (`LightProbeVolume`) | `scene.create("Room").setLightProbeVolume({.size = {12, 4, 12}, .countX = 7, .countY = 3, .countZ = 7})`, then `engine->bakeLightProbes()` | light that bounced, baked: see [Light probes](#light-probes) |
| **Ambient** | `scene.setAmbient(color)` | reaches every surface equally (default 0.25) |
| **Environment** | `scene.setEnvironment(handle)` | the sky, as above |

Colours of lights are **linear light values**, not sRGB: `(1, 1, 1)` is white, and the strength of a light is its colour times its intensity. The defaults (sun 0.75, ambient 0.25)
give a surface that faces the sun full brightness. Light may be brighter than 1: the scene is drawn in HDR.

```cpp
Lens::Scene& scene = engine->scene();
scene.create("Sun").setLight({.direction = {-0.5f, -1.0f, -0.3f}, .intensity = 0.8f});
scene.create("Lamp").setPointLight({.color = {1.0f, 0.4f, 0.1f}, .intensity = 6.0f, .radius = 10.0f}).transform().position = {2, 1, 0};
scene.setAmbient({0.1f, 0.1f, 0.15f});
```

### Colours

* **Light and material colours are linear.** A colour you picked in a paint program or took from a hex code is sRGB; convert with `color.toLinear()` before using it for a light or a
  material: `desc.baseColor = Lens::Color::fromHex(0xC8A040).toLinear();`.
* **Pictures** loaded as colour (`image`, `emissiveImage`) are read as sRGB and converted by the GPU for you.
* **Things drawn flat on screen** (canvas text and rectangles, debug lines) are sRGB, "as you see them".

### Light probes

A light does not light the things it does not reach, and a red wall does not tint the floor next to it. **Light probes** fix that by baking: a `LightProbeVolume` on an entity is a box with a grid of points (probes)
in it. `engine->bakeLightProbes()` goes to each point, looks at the scene in six directions and keeps what light arrives from each (an *ambient cube*: one colour for each of +X, -X, +Y, -Y, +Z, -Z). Afterwards a
surface inside the box is lit by the probes around it, blended, with the colour of what is near it.

```cpp
scene.create("Room").setLightProbeVolume({.size = {12, 4, 12}, .countX = 7, .countY = 3, .countZ = 7, .intensity = 1.0f}).transform().position = {0, 2, 0};
engine->bakeLightProbes();     // one bounce; bakeLightProbes(2) lets the light bounce twice, up to 3
```

* The bake is **not automatic**: do it once the scene is set up, and again after moving lights or things. It takes about 5 ms a probe (147 probes: 0.7 s), plus about the same again for each extra bounce.
* The baked light **replaces** the ambient colour and the sky's diffuse light inside the box, and fades out one grid cell beyond its edge. Only the **first** baked volume is used. If the volume is moved, resized or
  given other counts after the bake, it is not used until baked again (changing `intensity` is fine, and 0 turns it off).
* Probes capture what the sun, lamps and glowing materials light. Things that move are not in them: a probe is a picture of the scene as it was at the bake.
* With `graphics.ssgi` on as well, the probes give way where the rays of the global illumination meet something near (a wall next to a surface is counted once, by the rays) and give their full light everywhere else.
* `engine->clearLightProbes()` forgets them; `engine->lightProbeCount()` says how many probes are held. In a scene file the component is `"lightProbeVolume": { "size": [12, 4, 12], "count": [7, 3, 7], "intensity": 1 }`.
* At most 4096 probes in a volume (`maxLightProbes`). Each probe is six pixels of a small texture.

## Picture quality: settings

These are the player's choices (see [chapter 12](12-settings.md)); the engine limits them to what the machine can do.

| Setting | Meaning |
|---|---|
| `graphics.msaa` | anti-aliasing: 1 (off), 2, 4, 8 samples per pixel, as far as the GPU supports |
| `graphics.anisotropy` | ceiling for texture sharpness at grazing angles |
| `graphics.shadows` | `off`, `low` (1024 pixel shadow map), `medium` (2048), `high` (4096) |
| `graphics.contrast`, `graphics.saturation`, `graphics.warmth`, `graphics.vignette`, `graphics.vignetteRadius` | the look of the picture after the tone curve. The neutral values (1, 1, 0, 0) do nothing: the picture is exactly the one without them |
| `graphics.taa`, `graphics.taaHistory` | temporal anti-aliasing: each frame is drawn a fraction of a pixel to one side and the frames are blended, so edges and thin things are smooth (off by default; works with `msaa`). Moving objects are followed (each has a velocity); particles are drawn after the blend, glass in it. `Engine::renderToImage` draws eight frames for it, so a screenshot is the settled picture |
| `graphics.ssgi`, `graphics.ssgiRadius`, `graphics.ssgiIntensity` | global illumination in screen space: light that bounces off what is on the screen onto other things on it (a red wall tints the floor next to it), one bounce, taken from the picture of the last frame and filtered over frames (off by default; it needs a few frames to settle, and knows only what is on the screen) |
| `graphics.motionBlur`, `graphics.motionBlurStrength` | motion blur: a camera that moves or turns smears the picture along its movement, the near things more than the far (off by default; 0.5 is a shutter open for half the frame). Things that move by themselves blur too; glass and particles take the blur of what is behind them |
| `graphics.dof`, `graphics.dofFocusDistance`, `graphics.dofAperture`, `graphics.dofMaxBlur` | depth of field: sharp at the focus distance, blurred nearer and farther (off by default; change the focus from your game to look at something) |
| `graphics.ssr`, `graphics.ssrDistance`, `graphics.ssrIntensity` | reflections of the picture in shiny surfaces (metals, smooth things), in screen space: only what is on the screen is reflected (off by default). Only the material's `metallic` and `roughness` numbers count, not their textures |
| `graphics.ssao`, `graphics.ssaoRadius`, `graphics.ssaoIntensity` | ambient occlusion: ambient light is dimmer in creases and under things (screen space; off by default). Cut-out materials (alpha mode Mask) and glass are not in its depth |
| `graphics.bloom`, `graphics.bloomIntensity` | glow of light brighter than white (a material's `emissive` above 1, a lamp, the sun on metal): off by default |
| `graphics.shadowSoftness` | soft shadows: the size of the sun in degrees (1 by default, 0 to 10): the edge of a shadow is wider the higher the thing that casts it is above what it falls on |
| `graphics.shadowCascades`, `graphics.shadowDistance` | the shadow map is shared by up to 4 cascades (slices of the camera's view by distance: 3 by default), out to a distance (100 m by default): sharp shadows near, coarser far |
| `graphics.hdr` | draw in 16-bit floating point (default) or in an ordinary 8-bit image, where light above 1 is cut off |
| `graphics.exposure` | brightness in stops (+1 doubles the light), from -8 to 8 |
| `graphics.toneMapper` | how HDR light becomes screen colours: `aces` (filmic, the default), `reinhard`, `neutral` (keeps colours as they are), `linear` (cuts at 1) |
| `graphics.environment` | whether environments are used |
| `graphics.vsync` | `off`, `on`, `low-latency` |

### What the frame is made of

A frame is a list of passes: **shadows** (a depth-only picture from the sun) → **scene** (opaque things, then transparent ones far to near, in HDR with anti-aliasing) → **tone mapping**
(HDR to screen colours) → **canvas and overlay** (flat text and rectangles on top, not changed by exposure). You do not manage these; know them so that you understand, for example,
why canvas colours do not change with exposure, and why a transparent material must come after opaque ones.

## Looking at the scene without a window

`engine->renderToFile({1280, 720}, "out.png")` and `renderToImage(size, rgba, capacity)` draw the current scene into an image: handy for thumbnails and automated pictures. They need the
Vulkan backend (see [chapter 3](03-projects-and-building.md#headless-and-offscreen-use)).

## Limits to know

* 128 point lights drawn at once (the ones that matter most to the camera: bright, far-reaching and near; the picture is cut in tiles and a pixel checks only the lights that reach its tile); one sun (the first directional light).
* Canvas: 4096 things a frame; text height 4 to 256.
* Sounds: 64 voices; a sound decoded in memory may take 128 MB (stream long ones).
* Rigid bodies: 4096.
* No custom shaders or custom materials yet; no bloom or ambient occlusion yet (planned: see the [roadmap](../roadmap.md)).
