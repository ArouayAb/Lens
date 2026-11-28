#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/Handles.hpp>
#include <lens/core/Color.hpp>
#include <lens/core/Geometry.hpp>
#include <vector>
#include <lens/core/Shapes.hpp>

namespace Lens {

    // How a sound is kept. By default a file is read and decoded whole when it is loaded, so playing it costs nothing more (sound effects). `stream` keeps only the
    // file: it is read while it plays, so a long track (music) does not sit in memory (4 minutes of stereo are 40 MB decoded), and each voice of it has its own place
    // in the file.
    struct SoundOptions {
        bool stream = false;
    };

    // One drawable piece of an imported model.
    // How a texture is sampled: smoothed, repeated, blurred with distance. The defaults suit most textures.
    enum class TextureFilter { Nearest, Linear }; // Nearest keeps hard pixels (pixel art); Linear blends between them
    enum class TextureWrap { Repeat, Clamp, Mirror }; // what happens outside the 0..1 range of the picture

    struct TextureOptions {
        // Mipmaps are smaller copies of the texture (half size, quarter size ...) that the GPU picks from when the
        // surface is far away or seen at a slant. Without them, distant textures shimmer.
        bool mipmaps = true;
        TextureFilter filter = TextureFilter::Linear;
        TextureWrap wrapU = TextureWrap::Repeat;
        TextureWrap wrapV = TextureWrap::Repeat;
        // Anisotropic filtering keeps textures sharp at grazing angles (a floor seen almost edge-on). 1 turns it off;
        // the graphics card limits the value (usually 16).
        float anisotropy = 16.0f;
    };

    // What the numbers in a picture mean. Colours (what you see) are stored in sRGB, which the GPU converts to real light amounts when it reads
    // them. Data (normals, roughness, metallic, occlusion) must NOT be converted, or the values come out wrong.
    enum class ColorSpace { Srgb, Linear };

    // How a surface treats transparency. Opaque ignores the alpha. Mask is all-or-nothing: pixels with alpha below `alphaCutoff` are cut out
    // (leaves, fences). Blend mixes with what is behind (glass); blended objects are drawn after the opaque ones, far to near.
    enum class AlphaMode { Opaque, Mask, Blend };

    // What a surface is made of, in the way glTF describes it ("metallic-roughness" physically based material). Every texture is optional; an
    // invalid handle means "none", and then only the number next to it counts. When both are there they are multiplied.
    // Colours here are light amounts used as they are, like the colours of lights; turn a colour picked from an sRGB source (a hex code, a
    // paint program) into one with Color::toLinear().
    struct MaterialDesc {
        // The colour of the surface. For metals it is the colour of the reflection.
        TextureHandle baseColorTexture;       // sRGB
        Color baseColor{1.0f, 1.0f, 1.0f, 1.0f};
        // metallic: 0 = plastic, wood, stone ... 1 = bare metal. roughness: 0 = mirror, 1 = chalk.
        float metallic = 0.0f;
        float roughness = 1.0f;
        TextureHandle metallicRoughnessTexture; // linear; roughness in the green channel, metallic in the blue channel (the glTF convention)
        // Fake bumps: a picture of surface directions. Needs tangents (the engine creates them when a mesh has none).
        TextureHandle normalTexture;          // linear
        float normalScale = 1.0f;             // how strong the bumps are
        // Light the surface gives off by itself (a lamp, a screen). Not affected by lights.
        TextureHandle emissiveTexture;        // sRGB
        Color emissive{0.0f, 0.0f, 0.0f, 1.0f};
        // Baked darkness in creases, where ambient light cannot reach.
        TextureHandle occlusionTexture;       // linear, red channel
        float occlusionStrength = 1.0f;       // 0 = ignore the texture, 1 = fully used
        AlphaMode alphaMode = AlphaMode::Opaque;
        float alphaCutoff = 0.5f;             // only for AlphaMode::Mask
        bool doubleSided = false;             // draw the back of the triangles too (leaves, paper, anything open)
    };

    struct ModelPart {
        const char* name;         // valid as long as the model exists
        MeshHandle mesh;
        MaterialHandle material;
        Mat4 transform;           // placement inside the model
    };

    // A sky made by the engine, for a scene's environment: a gradient from the colour at the horizon up to the colour at the top, and down to the
    // colour of the ground, with an optional warm glow towards the sun. Colours are linear light, and can be brighter than 1.
    struct SkyDesc {
        Color zenith{0.25f, 0.45f, 0.85f};  // straight up
        Color horizon{0.75f, 0.85f, 0.95f}; // all around at eye level
        Color ground{0.25f, 0.22f, 0.2f};   // straight down (what is below the horizon)
        Vec3 sunDirection{-0.5f, -1.0f, -0.3f}; // the way the sun's light travels (as DirectionalLight::direction): the glow is on the opposite side
        Color sunGlow{1.0f, 0.85f, 0.6f};   // the colour of the glow around the sun
        float sunGlowStrength{0.0f};        // how bright it is (0: none). It is a soft haze, not the sun itself: the sun is the scene's directional light
        float intensity{1.0f};              // multiplies all the light of the sky
    };

    // Where a load that runs in the background is (see Assets::loadModelAsync).
    enum class LoadState {
        Pending, // still being read and decoded, or waiting for its turn to be made
        Ready,   // done: take the result with Assets::takeModel (or takeTexture, takeEnvironment)
        Failed,  // could not be loaded: Assets::loadError says why. Also what a handle that finds no request says.
    };

    // Everything loaded from files or created in code: meshes, textures, materials, models and environments, on the GPU. You refer to them with handles.
    // Functions that can fail return an invalid handle (or false) and Lens::lastError() says why.
    //
    // How long they live:
    // * Everything you make or load is yours to `release`, one call for each. Until then it lives as long as the engine.
    // * Loading the same file again (with the same options) does not load it again: you get the same handle, and one more thing to release.
    // * A material keeps its textures alive, and a model the meshes and materials it made, so you can release a texture as soon as you made the materials
    //   that use it. Something that is released while it is still shown or placed is simply not drawn from then on (nothing crashes).
    // * A handle that was released, or never made, or belongs to another engine, is found out and reported; it is never taken for another asset.
    // * A name can be used by one asset of a kind at a time: making a second one with the same name fails.
    // * The cube, the white and checker materials and the textures behind them belong to the engine and cannot be released.
    class Assets {
    public:
        // Built in: a cube mesh, a plain white material (the default) and a checkerboard material.
        [[nodiscard]] virtual MeshHandle cube() const = 0;
        [[nodiscard]] virtual MaterialHandle whiteMaterial() const = 0;
        [[nodiscard]] virtual MaterialHandle checkerMaterial() const = 0;

        // Your own shapes. `name` is optional; named assets can be found again and used by scene files.
        virtual MeshHandle createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                                      const char* name = nullptr) = 0;
        // The same with coarser versions for distance (see MeshLod): `lods` are `lodCount` lists over the same vertices, finest first, each with fewer triangles and a bigger error than the one before. A list that
        // is not made of triangles of these vertices, or one that is not coarser, is a mistake (reported, no mesh is made).
        virtual MeshHandle createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount, const MeshLodView* lods, size_t lodCount,
                                      const char* name) = 0;
        // A picture for materials to use; one texture can be shared by many materials. 4 bytes per pixel (red, green, blue, alpha).
        virtual TextureHandle createTexture(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, ColorSpace colorSpace,
                                            const char* name, const TextureOptions& options) = 0;
        // A texture from an image file (PNG, JPEG, ...).
        virtual TextureHandle loadTexture(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options) = 0;
        // A material from its description. Numbers outside their range (roughness 1.5) are brought back into it. A texture handle that does
        // not belong to these assets makes the call fail (invalid handle, Lens::lastError() says why).
        virtual MaterialHandle createMaterial(const MaterialDesc& description, const char* name) = 0;
        // The simple way: a material that is just a colour picture (sRGB, rough, not metallic). 4 bytes per pixel, `width * height` pixels.
        virtual MaterialHandle createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name,
                                              const TextureOptions& options) = 0;
        // A material from an image file (PNG, JPEG, ...).
        virtual MaterialHandle loadMaterial(const char* imagePath, const char* name, const TextureOptions& options) = 0;
        // A glTF 2.0 file (.gltf with its files next to it, or a single .glb). Place it with Scene::instantiate.
        virtual ModelHandle loadModel(const char* path) = 0;

        // An environment: the sky around a scene (Scene::setEnvironment), which lights what it surrounds, is reflected by shiny things (metals above
        // all, which have nothing else to show) and is drawn as the background. Opt-in: a scene has none until it sets one. This one is made by the
        // engine from a few colours...
        virtual EnvironmentHandle createSkyEnvironment(const SkyDesc& sky, const char* name) = 0;
        // ...and this one is a picture of the whole sky as an equirectangular Radiance .hdr file (twice as wide as it is high). `intensity` multiplies
        // its light. Invalid handle, and Lens::lastError(), if the file cannot be read.
        virtual EnvironmentHandle loadEnvironment(const char* hdrPath, float intensity, const char* name) = 0;

        // Loading in the background. The three kinds that take the longest, a texture, a model and an environment, can be loaded without stopping the game: the file is read and decoded on
        // the engine's worker threads (settings().performance.threads), and the result is made on the GPU a little at a time (a few milliseconds a frame at most), so that a frame does not
        // stall. The call returns at once with a request, and the game goes on and asks `loadState(request)` each frame, or whenever it likes.
        //   const LoadHandle request = assets.loadModelAsync("level2.glb");
        //   ...
        //   if (assets.loadState(request) == LoadState::Ready) { const ModelHandle level = assets.takeModel(request); ... }
        // The asset is made in the order the requests were made, by the engine's frame (Engine::beginFrame), never in the middle of your own code. Take it when it is Ready: `takeX` gives you
        // the asset and its reference (you release it, as with any load) and the request is spent, but still has to be released. A request that is released first gives the asset back too: nothing
        // is lost or leaked. A file that was loaded already is Ready at once (and one more reference). Another thread may not call these: like everything else they are for the engine's thread.
        virtual LoadHandle loadTextureAsync(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options) = 0;
        virtual LoadHandle loadModelAsync(const char* path) = 0;
        virtual LoadHandle loadEnvironmentAsync(const char* hdrPath, float intensity, const char* name) = 0;
        // Where a request is. A handle that finds no request (never made, released, or from another engine) says Failed.
        [[nodiscard]] virtual LoadState loadState(LoadHandle request) const = 0;
        // Why a request Failed, or an empty text. Valid until the request is released.
        [[nodiscard]] virtual const char* loadError(LoadHandle request) const = 0;
        // The result of a Ready request of the kind the function says: invalid handle, and Lens::lastError() says why, if the request is not Ready, is of another kind, or was taken already.
        virtual TextureHandle takeTexture(LoadHandle request) = 0;
        virtual ModelHandle takeModel(LoadHandle request) = 0;
        virtual EnvironmentHandle takeEnvironment(LoadHandle request) = 0;
        // Forgets a request. What it made and you did not take is released. False for a handle that finds nothing.
        virtual bool release(LoadHandle request) = 0;
        // How many requests are not done yet.
        [[nodiscard]] virtual size_t pendingLoads() const = 0;

        // A font for the canvas (Canvas, TextStyle::font) from a TrueType file (.ttf). `name` is optional. Letters from space to ~ (plain ASCII) are drawn.
        // Invalid handle, and Lens::lastError(), if the file cannot be read. The engine has a font of its own (a monospace one) that text uses without one.
        virtual FontHandle loadFont(const char* ttfPath, const char* name) = 0;

        // A sound for Audio from a file: WAV, MP3, FLAC or Ogg Vorbis (found out by what is in the file, not by its name). `name` is optional. Invalid handle, and
        // Lens::lastError(), if the file cannot be read or is not sound, or (not streamed) is too long to keep decoded (about 6 minutes of stereo: stream it).
        virtual SoundHandle loadSound(const char* path, const char* name, const SoundOptions& options) = 0;
        // A sound from samples you made: `frameCount` frames of `channels` (1 or 2) interleaved samples from -1 to 1, played at `sampleRate` frames a second.
        virtual SoundHandle createSound(uint32_t channels, uint32_t sampleRate, const float* samples, size_t frameCount, const char* name) = 0;
        // How long a sound is, in seconds (0 for a handle that finds nothing).
        [[nodiscard]] virtual float soundDuration(SoundHandle sound) const = 0;

        // Gives back what you made or loaded (one reference; see above). The memory is freed when the GPU is done with it, a few frames later. False, and
        // Lens::lastError() says why, for a handle that finds nothing or an asset that is built in.
        // The smallest box around the vertices of a mesh, in the mesh's own space. False (and the corners left alone) for a mesh that does not exist or was released.
        virtual bool meshBounds(MeshHandle mesh, Vec3* boxMin, Vec3* boxMax) const = 0;
        virtual bool release(MeshHandle mesh) = 0;
        virtual bool release(TextureHandle texture) = 0;
        virtual bool release(MaterialHandle material) = 0;
        virtual bool release(ModelHandle model) = 0;
        virtual bool release(EnvironmentHandle environment) = 0;
        virtual bool release(FontHandle font) = 0; // text already written with it this frame is still drawn
        virtual bool release(SoundHandle sound) = 0; // voices that play it go on to the end
        [[nodiscard]] virtual SoundHandle findSound(const char* name) const = 0;
        [[nodiscard]] virtual MeshHandle findMesh(const char* name) const = 0;
        [[nodiscard]] virtual MaterialHandle findMaterial(const char* name) const = 0;
        [[nodiscard]] virtual TextureHandle findTexture(const char* name) const = 0;
        [[nodiscard]] virtual EnvironmentHandle findEnvironment(const char* name) const = 0;
        [[nodiscard]] virtual FontHandle findFont(const char* name) const = 0;

        // The meshes of a model (what modelPart lists), and how many entities Scene::instantiate makes for it: the root, a node for every node of the file
        // and one more for each mesh of a node that has several.
        [[nodiscard]] virtual size_t modelPartCount(ModelHandle model) const = 0;
        [[nodiscard]] virtual size_t modelEntityCount(ModelHandle model) const = 0;
        [[nodiscard]] virtual ModelPart modelPart(ModelHandle model, size_t index) const = 0;

        // Conveniences that live in this header and run in your program.
        LoadHandle loadTextureAsync(const char* imagePath, ColorSpace colorSpace, const char* name = nullptr)
        {
            return loadTextureAsync(imagePath, colorSpace, name, TextureOptions{});
        }
        LoadHandle loadEnvironmentAsync(const char* hdrPath, float intensity = 1.0f)
        {
            return loadEnvironmentAsync(hdrPath, intensity, nullptr);
        }
        MeshHandle createMesh(const MeshData& data, const char* name = nullptr)
        {
            if (data.lods.empty()) return createMesh(data.vertices.data(), data.vertices.size(), data.indices.data(), data.indices.size(), name);
            std::vector<MeshLodView> views;
            views.reserve(data.lods.size());
            for (const MeshLod& lod : data.lods) views.push_back({lod.indices.data(), lod.indices.size(), lod.error});
            return createMesh(data.vertices.data(), data.vertices.size(), data.indices.data(), data.indices.size(), views.data(), views.size(), name);
        }
        TextureHandle createTexture(const ImageData& image, ColorSpace colorSpace, const char* name = nullptr, const TextureOptions& options = {})
        {
            return createTexture(image.width, image.height, image.pixels.data(), colorSpace, name, options);
        }
        TextureHandle loadTexture(const char* imagePath, ColorSpace colorSpace, const char* name = nullptr)
        {
            return loadTexture(imagePath, colorSpace, name, TextureOptions{});
        }
        MaterialHandle createMaterial(const MaterialDesc& description)
        {
            return createMaterial(description, nullptr);
        }
        MaterialHandle createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name = nullptr)
        {
            return createMaterial(width, height, rgbaPixels, name, TextureOptions{});
        }
        MaterialHandle createMaterial(const ImageData& image, const char* name = nullptr, const TextureOptions& options = {})
        {
            return createMaterial(image.width, image.height, image.pixels.data(), name, options);
        }
        EnvironmentHandle createSkyEnvironment(const SkyDesc& sky = {})
        {
            return createSkyEnvironment(sky, nullptr);
        }
        EnvironmentHandle loadEnvironment(const char* hdrPath, float intensity = 1.0f)
        {
            return loadEnvironment(hdrPath, intensity, nullptr);
        }
        MaterialHandle loadMaterial(const char* imagePath, const char* name = nullptr)
        {
            return loadMaterial(imagePath, name, TextureOptions{});
        }
        FontHandle loadFont(const char* ttfPath)
        {
            return loadFont(ttfPath, nullptr);
        }
        SoundHandle loadSound(const char* path, const char* name = nullptr)
        {
            return loadSound(path, name, SoundOptions{});
        }
        SoundHandle loadSound(const char* path, const SoundOptions& options)
        {
            return loadSound(path, nullptr, options);
        }
        SoundHandle createSound(uint32_t channels, uint32_t sampleRate, const float* samples, size_t frameCount)
        {
            return createSound(channels, sampleRate, samples, frameCount, nullptr);
        }

    protected:
        ~Assets() = default; // owned by the Engine
    };

} // Lens
