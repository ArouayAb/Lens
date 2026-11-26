#pragma once

#include <lens/Assets.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "engine/Environment.hpp"
#include "engine/Material.hpp"
#include "engine/Mesh.hpp"
#include "engine/ModelData.hpp"
#include "rhi/Device.hpp"
#include "util/ThreadGuard.hpp"

namespace Lens::Internal {

    // Owns the meshes, materials and models. The functions without an Assets-interface signature are for the
    // engine's own use and throw on failure; the interface functions catch and report through Lens::lastError().
    // The device must outlive the assets.
    class AssetsImpl final : public Assets, Immovable {
    public:
        explicit AssetsImpl(Rhi::Device& device);

        // --- engine-internal (throwing) -----------------------------------------------------------------------
        MeshHandle addMesh(const MeshData& data, const std::string& name = {});
        TextureHandle addTexture(const ImageData& image, ColorSpace colorSpace, const std::string& name = {}, const TextureOptions& options = {});
        MaterialHandle addMaterial(const MaterialDesc& description, const std::string& name = {});
        // The simple material: a colour picture, sRGB, rough, not metallic.
        MaterialHandle addMaterial(const ImageData& baseColor, const std::string& name = {}, const TextureOptions& options = {});
        ModelHandle addModel(ModelData model);
        EnvironmentHandle addSkyEnvironment(const SkyDesc& sky, const std::string& name = {});
        EnvironmentHandle addEnvironment(const HdrImage& image, float intensity, const std::string& name = {});

        [[nodiscard]] const Mesh& mesh(MeshHandle handle) const;
        [[nodiscard]] const Material& material(MaterialHandle handle) const;
        [[nodiscard]] const Rhi::Texture& texture(TextureHandle handle) const;
        [[nodiscard]] const ModelData& model(ModelHandle handle) const;
        // The environment, or null for an invalid handle or one that is not these assets'.
        [[nodiscard]] Environment* environment(EnvironmentHandle handle) const noexcept;
        [[nodiscard]] size_t environmentCount() const noexcept { return environments_.size(); }
        [[nodiscard]] const Rhi::BindGroupLayout& materialLayout() const noexcept { return *materialLayout_; }
        [[nodiscard]] MaterialHandle defaultMaterial() const noexcept { return white_; }
        [[nodiscard]] size_t meshCount() const noexcept { return meshes_.size(); }
        [[nodiscard]] size_t materialCount() const noexcept { return materials_.size(); }
        // Includes the three stand-ins every assets object makes for itself (white colour, white data, flat normal).
        [[nodiscard]] size_t textureCount() const noexcept { return textures_.size(); }
        // Memory the assets use on the GPU, in bytes.
        [[nodiscard]] uint64_t meshBytes() const noexcept { return meshBytes_; }
        [[nodiscard]] uint64_t textureBytes() const noexcept { return textureBytes_; }

        // --- Assets interface -----------------------------------------------------------------------------------
        MeshHandle cube() const override { return cube_; }
        MaterialHandle whiteMaterial() const override { return white_; }
        MaterialHandle checkerMaterial() const override { return checker_; }

        MeshHandle createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                              const char* name = nullptr) override;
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
        using Assets::createSkyEnvironment;
        using Assets::loadEnvironment;

        MeshHandle findMesh(const char* name) const override;
        MaterialHandle findMaterial(const char* name) const override;
        TextureHandle findTexture(const char* name) const override;
        EnvironmentHandle findEnvironment(const char* name) const override;
        size_t modelPartCount(ModelHandle model) const override;
        ModelPart modelPart(ModelHandle model, size_t index) const override;

    private:
        ThreadGuard thread_; // every call comes from the thread that made the assets
        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> materialLayout_;
        std::vector<std::unique_ptr<Mesh>> meshes_;
        std::vector<std::unique_ptr<Rhi::Texture>> textures_;
        std::vector<std::unique_ptr<Material>> materials_;
        std::vector<ModelData> models_;
        std::vector<std::unique_ptr<Environment>> environments_;
        std::unordered_map<std::string, EnvironmentHandle> environmentNames_;
        std::unordered_map<std::string, MeshHandle> meshNames_;
        std::unordered_map<std::string, MaterialHandle> materialNames_;
        std::unordered_map<std::string, TextureHandle> textureNames_;
        uint64_t meshBytes_{0};
        uint64_t textureBytes_{0};
        // What a material slot shows when the user gave no texture: white colour, white data (so the number alone counts), a flat normal map.
        TextureHandle plainColor_;
        TextureHandle plainData_;
        TextureHandle plainNormal_;
        MeshHandle cube_;
        MaterialHandle white_;
        MaterialHandle checker_;
    };

} // Lens::Internal
