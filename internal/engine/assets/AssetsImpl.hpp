#pragma once

#include "engine/assets/TextureSource.hpp"

#include <filesystem>
#include <lens/assets/Assets.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include <vector>
#include "engine/assets/AssetLoader.hpp"
#include "engine/assets/AssetPool.hpp"
#include "engine/environment/Environment.hpp"
#include "engine/fonts/FontBank.hpp"
#include "engine/fonts/FontFace.hpp"
#include "engine/materials/Material.hpp"
#include "engine/geometry/Mesh.hpp"
#include "engine/assets/SoundFile.hpp"
#include "engine/assets/ModelData.hpp"
#include "rhi/Device.hpp"
#include "util/threading/ThreadGuard.hpp"
#include "util/threading/WorkerPool.hpp"

namespace Lens::Internal {

    // A font a game loaded: its name and the font itself, which text keeps using even if the asset is released first.
    struct FontData {
        std::string name;
        std::shared_ptr<const FontFace> face;
    };

    // A sound a game loaded or made: its name, what it is, and either its samples (decoded whole; shared with the voices that play it, so releasing the sound
    // does not cut them off) or, for a streamed one, the file to read from as it plays.
    struct SoundData {
        std::string name;
        SoundInfo info;
        std::shared_ptr<const SoundPcm> pcm; // null for a streamed sound
        std::filesystem::path path;          // the file; empty for a sound made of samples
        [[nodiscard]] bool streamed() const noexcept { return pcm == nullptr; }
    };

    // Owns the meshes, textures, materials, models, environments, fonts and sounds. The functions without an Assets-interface signature are for the engine's own use
    // and throw on failure; the interface functions catch and report through Lens::lastError(). The device must outlive the assets.
    //
    // How long things live: everything made has one reference, the maker's, and `release` gives it back. A material also holds a reference to each of its
    // textures, and a model to the meshes and materials of its import, so a texture is not destroyed under a material that shows it. Loading the same
    // file again (with the same options) gives the same asset and one more reference. When the last reference goes, the asset leaves its pool at once (its
    // handle finds nothing from then on) but is only destroyed when the frames that may still be using it have finished (see frameFinished).
    class AssetsImpl final : public Assets, Immovable {
    public:
        explicit AssetsImpl(Rhi::Device& device);

        // --- engine-internal (throwing) -----------------------------------------------------------------------
        // A name that is already used by an asset of the same kind is an error. `key` is what loads of the same thing share.
        MeshHandle addMesh(const MeshData& data, const std::string& name = {});
        TextureHandle addTexture(const ImageData& image, ColorSpace colorSpace, const std::string& name = {}, const TextureOptions& options = {},
                                 const std::string& key = {});
        // A texture from a picture read from disk: made from its compressed copy when there is one and the device can sample it, else from the pixels (the original is decoded then).
        TextureHandle addTexture(const TextureSource& source, ColorSpace colorSpace, const std::string& name = {}, const TextureOptions& options = {}, const std::string& key = {});
        MaterialHandle addMaterial(const MaterialDesc& description, const std::string& name = {}, const std::string& key = {});
        // The simple material: a colour picture, sRGB, rough, not metallic. The material holds the only reference to its texture.
        MaterialHandle addMaterial(const ImageData& baseColor, const std::string& name = {}, const TextureOptions& options = {});
        ModelHandle addModel(ModelData model, const std::string& key = {});
        EnvironmentHandle addSkyEnvironment(const SkyDesc& sky, const std::string& name = {});
        EnvironmentHandle addEnvironment(const HdrImage& image, float intensity, const std::string& name = {}, const std::string& key = {});
        FontHandle addFont(std::shared_ptr<const FontFace> face, const std::string& name = {}, const std::string& key = {});
        SoundHandle addSound(SoundData data, const std::string& key = {});

        // From files, shared: the same file with the same options is loaded once. Every call is one reference, to be released.
        TextureHandle textureFromFile(const std::filesystem::path& path, ColorSpace colorSpace, const std::string& name, const TextureOptions& options);
        MaterialHandle materialFromFile(const std::filesystem::path& path, const std::string& name, const TextureOptions& options);
        ModelHandle modelFromFile(const std::filesystem::path& path);
        EnvironmentHandle environmentFromFile(const std::filesystem::path& path, float intensity, const std::string& name);
        FontHandle fontFromFile(const std::filesystem::path& path, const std::string& name);
        SoundHandle soundFromFile(const std::filesystem::path& path, const std::string& name, const SoundOptions& options);

        // One reference less (see above). Throw for a handle that finds nothing, and for the assets every engine has (they cannot be released).
        void dropMesh(MeshHandle handle);
        void dropTexture(TextureHandle handle);
        void dropMaterial(MaterialHandle handle);
        void dropModel(ModelHandle handle);
        void dropEnvironment(EnvironmentHandle handle);
        void dropFont(FontHandle handle);
        void dropSound(SoundHandle handle);

        // The assets, or an exception for a handle that finds nothing (never set, released, or from other assets).
        [[nodiscard]] const Mesh& mesh(MeshHandle handle) const;
        [[nodiscard]] const Material& material(MaterialHandle handle) const;
        [[nodiscard]] const Rhi::Texture& texture(TextureHandle handle) const;
        [[nodiscard]] const ModelData& model(ModelHandle handle) const;
        // The same without exceptions, for drawing: null where there is nothing, so that an entity that still names a released mesh is not drawn.
        [[nodiscard]] const Mesh* tryMesh(MeshHandle handle) const noexcept { return meshes_.find(handle); }
        // The material, or the default one for a handle that was not set or finds nothing.
        // The names of the assets of a kind ("mesh", "material", "texture", "environment", "sound" or "font"), sorted. Throws std::invalid_argument for another kind.
        [[nodiscard]] std::vector<std::string> assetNames(const std::string& kind) const;
        // The names the assets were given (empty when there is none), to say what an entity is drawn with.
        [[nodiscard]] const std::string& meshName(MeshHandle handle) const noexcept { return meshes_.nameOf(handle); }
        [[nodiscard]] const std::string& materialName(MaterialHandle handle) const noexcept { return materials_.nameOf(handle); }
        [[nodiscard]] const std::string& soundName(SoundHandle handle) const noexcept { return sounds_.nameOf(handle); }
        // The material of a handle, or null for one that names none (never made, or released).
        [[nodiscard]] const Material* tryMaterial(MaterialHandle handle) const noexcept { return materials_.find(handle); }
        [[nodiscard]] const Material& materialOrDefault(MaterialHandle handle) const noexcept;
        // The environment, or null for a handle that finds nothing.
        [[nodiscard]] Environment* environment(EnvironmentHandle handle) const noexcept { return environments_.find(handle); }

        // The sound of the handle, or an exception for a handle that finds nothing. The reference is good until the next change of the assets.
        [[nodiscard]] const SoundData& sound(SoundHandle handle) const;
        [[nodiscard]] size_t soundCount() const noexcept { return sounds_.size(); }

        // The font of the handle; the font of the library for a handle that was not set or finds nothing (a released font, a font of other assets).
        [[nodiscard]] std::shared_ptr<const FontFace> fontOrDefault(FontHandle handle) const noexcept;
        // The baked sizes of the fonts, kept between frames (it is a cache: it changes what is baked, not what is true).
        [[nodiscard]] FontBank& fontBank() const noexcept { return fontBank_; }
        [[nodiscard]] size_t fontCount() const noexcept { return fonts_.size(); }

        [[nodiscard]] const Rhi::BindGroupLayout& materialLayout() const noexcept { return *materialLayout_; }
        [[nodiscard]] MaterialHandle defaultMaterial() const noexcept { return white_; }
        [[nodiscard]] size_t environmentCount() const noexcept { return environments_.size(); }
        [[nodiscard]] size_t meshCount() const noexcept { return meshes_.size(); }
        [[nodiscard]] size_t materialCount() const noexcept { return materials_.size(); }
        // Includes the three stand-ins every assets object makes for itself (white colour, white data, flat normal).
        [[nodiscard]] size_t textureCount() const noexcept { return textures_.size(); }
        // Memory the assets use on the GPU, in bytes (what was released no longer counts).
        [[nodiscard]] uint64_t meshBytes() const noexcept { return meshBytes_; }
        [[nodiscard]] uint64_t textureBytes() const noexcept { return textureBytes_; }
        // How many of the biggest mip levels of the pictures loaded from files from now on are left out (the `graphics.textureMipSkip` setting). 0 to maximumTextureMipSkip.
        void setTextureMipSkip(int skip) noexcept { textureMipSkip_ = skip; }
        // How many released assets wait for the GPU to be done with them.
        [[nodiscard]] size_t retiredCount() const noexcept { return retired_.size(); }

        // --- loading in the background (the engine's frame calls these) ------------------------------------------
        // How many threads read and decode files for the loads that run in the background (0: the engine's thread does it, inside updateLoads).
        void setLoadWorkers(int workers) { pool_.setWorkers(workers); }
        // Makes what the workers have decoded, for at most `budgetMilliseconds` (see AssetLoader::update). Returns how many requests it finished.
        size_t updateLoads(double budgetMilliseconds)
        {
            thread_.check("Assets::updateLoads");
            return loads_.update(budgetMilliseconds);
        }
        // The asset of a file that was loaded already, with one more reference, or an invalid handle.
        [[nodiscard]] TextureHandle loadedTexture(const std::filesystem::path& path, ColorSpace colorSpace, const TextureOptions& options);
        [[nodiscard]] ModelHandle loadedModel(const std::filesystem::path& path);
        [[nodiscard]] EnvironmentHandle loadedEnvironment(const std::filesystem::path& path, float intensity);
        // What a load makes from what was decoded: the asset of that file if it has been made meanwhile (one more reference), or a new one. Throws when it cannot be made.
        TextureHandle textureFromDecoded(const std::filesystem::path& path, TextureSource&& source, ColorSpace colorSpace, const std::string& name, const TextureOptions& options);
        ModelHandle modelFromPrepared(const std::filesystem::path& path, PreparedModel&& prepared);
        EnvironmentHandle environmentFromDecoded(const std::filesystem::path& path, HdrImage&& image, float intensity, const std::string& name);

        // A frame is finished: `frame` frames so far, and the GPU may have `framesInFlight` of them under way. What was released long enough ago is destroyed.
        void frameFinished(uint64_t frame, uint32_t framesInFlight);

        // --- Assets interface -----------------------------------------------------------------------------------
        MeshHandle cube() const override { return cube_; }
        MaterialHandle whiteMaterial() const override { return white_; }
        MaterialHandle checkerMaterial() const override { return checker_; }

        MeshHandle createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                              const char* name = nullptr) override;
        MeshHandle createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount, const MeshLodView* lods, size_t lodCount,
                              const char* name) override;
        TextureHandle createTexture(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, ColorSpace colorSpace, const char* name,
                                    const TextureOptions& options) override;
        TextureHandle loadTexture(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options) override;
        MaterialHandle createMaterial(const MaterialDesc& description, const char* name) override;
        MaterialHandle createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name,
                                      const TextureOptions& options) override;
        using Assets::createTexture;
        using Assets::loadTexture;
        MaterialHandle loadMaterial(const char* imagePath, const char* name, const TextureOptions& options) override;
        using Assets::createMaterial; // keeps the inline overloads of the interface visible
        using Assets::loadMaterial;
        ModelHandle loadModel(const char* path) override;
        EnvironmentHandle createSkyEnvironment(const SkyDesc& sky, const char* name) override;
        EnvironmentHandle loadEnvironment(const char* hdrPath, float intensity, const char* name) override;
        FontHandle loadFont(const char* ttfPath, const char* name) override;
        using Assets::loadFont;
        SoundHandle loadSound(const char* path, const char* name, const SoundOptions& options) override;
        SoundHandle createSound(uint32_t channels, uint32_t sampleRate, const float* samples, size_t frameCount, const char* name) override;
        [[nodiscard]] float soundDuration(SoundHandle sound) const override;
        using Assets::loadSound;
        using Assets::createSound;
        using Assets::createSkyEnvironment;
        using Assets::loadEnvironment;

        bool meshBounds(MeshHandle handle, Vec3* boxMin, Vec3* boxMax) const override;
        bool release(MeshHandle handle) override;
        bool release(TextureHandle handle) override;
        bool release(MaterialHandle handle) override;
        bool release(ModelHandle handle) override;
        bool release(EnvironmentHandle handle) override;
        bool release(FontHandle handle) override;
        bool release(SoundHandle handle) override;
        bool release(LoadHandle request) override;

        LoadHandle loadTextureAsync(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options) override;
        LoadHandle loadModelAsync(const char* path) override;
        LoadHandle loadEnvironmentAsync(const char* hdrPath, float intensity, const char* name) override;
        [[nodiscard]] LoadState loadState(LoadHandle request) const override { return loads_.state(request); }
        [[nodiscard]] const char* loadError(LoadHandle request) const override { return loads_.error(request); }
        TextureHandle takeTexture(LoadHandle request) override;
        ModelHandle takeModel(LoadHandle request) override;
        EnvironmentHandle takeEnvironment(LoadHandle request) override;
        [[nodiscard]] size_t pendingLoads() const override { return loads_.pending(); }
        using Assets::loadTextureAsync;
        using Assets::loadEnvironmentAsync;

        MeshHandle findMesh(const char* name) const override;
        MaterialHandle findMaterial(const char* name) const override;
        TextureHandle findTexture(const char* name) const override;
        EnvironmentHandle findEnvironment(const char* name) const override;
        FontHandle findFont(const char* name) const override;
        SoundHandle findSound(const char* name) const override;
        size_t modelPartCount(ModelHandle model) const override;
        size_t modelEntityCount(ModelHandle model) const override;
        ModelPart modelPart(ModelHandle model, size_t index) const override;

    private:
        // A released asset waits here, with the frame it was released in, until the GPU is done with it.
        struct Retired {
            uint64_t frame;
            std::shared_ptr<void> asset;
        };
        template<typename Asset>
        void retire(std::unique_ptr<Asset> asset)
        {
            retired_.push_back({frame_, std::shared_ptr<void>(std::move(asset))});
        }

        // The assets every engine has (the cube, the white and checker materials, the stand-in textures) are not for the user to release.
        static void requireReleasable(bool builtIn);
        [[nodiscard]] bool isBuiltIn(MeshHandle handle) const noexcept { return handle == cube_; }
        [[nodiscard]] bool isBuiltIn(MaterialHandle handle) const noexcept { return handle == white_ || handle == checker_; }
        [[nodiscard]] bool isBuiltIn(TextureHandle handle) const noexcept { return handle == plainColor_ || handle == plainData_ || handle == plainNormal_ || handle == checkerTexture_; }
        [[nodiscard]] bool isBuiltIn(ModelHandle) const noexcept { return false; }
        [[nodiscard]] bool isBuiltIn(EnvironmentHandle) const noexcept { return false; }
        [[nodiscard]] bool isBuiltIn(FontHandle) const noexcept { return false; }
        [[nodiscard]] bool isBuiltIn(SoundHandle) const noexcept { return false; }

        Rhi::Device& device_;
        ThreadGuard thread_; // every call comes from the thread that made the assets
        std::unique_ptr<Rhi::BindGroupLayout> materialLayout_;
        AssetPool<MeshTag, Mesh> meshes_;
        AssetPool<TextureTag, Rhi::Texture> textures_;
        AssetPool<MaterialTag, Material> materials_;
        AssetPool<ModelTag, ModelData> models_;
        AssetPool<EnvironmentTag, Environment> environments_;
        AssetPool<FontTag, FontData> fonts_;
        AssetPool<SoundTag, SoundData> sounds_;
        mutable FontBank fontBank_;
        std::vector<Retired> retired_;
        WorkerPool pool_{0};         // before the loader, which gives it jobs: destroyed after it
        AssetLoader loads_{*this, pool_};
        uint64_t frame_{0};
        uint64_t meshBytes_{0};
        uint64_t textureBytes_{0};
        int textureMipSkip_{0};
        // What a material slot shows when the user gave no texture: white colour, white data (so the number alone counts), a flat normal map.
        TextureHandle plainColor_;
        TextureHandle plainData_;
        TextureHandle plainNormal_;
        MeshHandle cube_;
        MaterialHandle white_;
        MaterialHandle checker_;
        TextureHandle checkerTexture_; // the picture of the checker material, which holds the only reference to it
    };

} // Lens::Internal
