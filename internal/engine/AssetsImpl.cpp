#include "engine/AssetsImpl.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "engine/GltfImporter.hpp"
#include "engine/Tangents.hpp"
#include "platform/ImageIO.hpp"
#include "util/Errors.hpp"
#include "util/Text.hpp"
#include "util/Pixels.hpp"

namespace Lens::Internal {

    AssetsImpl::AssetsImpl(Rhi::Device& device) : device_(device)
    {
        // Set 1, the material: its numbers, then the textures: base colour, metallic-roughness, normal, emissive, occlusion.
        const Rhi::ShaderStage fragment = Rhi::ShaderStage::Fragment;
        materialLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::UniformBuffer, fragment},
            {1, Rhi::BindingType::SampledTexture, fragment},
            {2, Rhi::BindingType::SampledTexture, fragment},
            {3, Rhi::BindingType::SampledTexture, fragment},
            {4, Rhi::BindingType::SampledTexture, fragment},
            {5, Rhi::BindingType::SampledTexture, fragment},
        }});

        TextureOptions single;
        single.mipmaps = false; // one pixel
        plainColor_ = addTexture(ImageData{1, 1, {255, 255, 255, 255}}, ColorSpace::Srgb, {}, single);
        plainData_ = addTexture(ImageData{1, 1, {255, 255, 255, 255}}, ColorSpace::Linear, {}, single);
        plainNormal_ = addTexture(ImageData{1, 1, {128, 128, 255, 255}}, ColorSpace::Linear, {}, single); // (0, 0, 1) once unpacked

        white_ = addMaterial(MaterialDesc{}, "white");
        checker_ = addMaterial(makeCheckerboard(), "checker");
        cube_ = addMesh(makeCube(), "cube");
    }

    MeshHandle AssetsImpl::addMesh(const MeshData& data, const std::string& name)
    {
        if (data.vertices.empty() || data.indices.empty()) {
            throw std::invalid_argument("A mesh needs at least one vertex and one index");
        }
        for (const uint32_t index : data.indices) {
            if (index >= data.vertices.size()) {
                throw std::invalid_argument("A mesh index points past the last vertex");
            }
        }
        // Normal maps need tangents; meshes that come without get them here (and meshes that have them keep theirs).
        MeshData prepared;
        const MeshData* source = &data;
        if (!hasTangents(data)) {
            prepared = data;
            generateTangents(prepared);
            source = &prepared;
        }
        meshes_.push_back(std::make_unique<Mesh>(device_, *source));
        meshBytes_ += meshes_.back()->bytes();
        const MeshHandle handle{static_cast<uint32_t>(meshes_.size() - 1)};
        if (!name.empty()) meshNames_[name] = handle;
        return handle;
    }

    TextureHandle AssetsImpl::addTexture(const ImageData& image, ColorSpace colorSpace, const std::string& name, const TextureOptions& options)
    {
        if (image.width == 0 || image.height == 0 || image.pixels.size() != rgbaByteCount(image.width, image.height)) {
            throw std::invalid_argument("A texture image needs 4 bytes per pixel");
        }
        textures_.push_back(device_.createTexture(textureDesc(image, options, colorSpace), image.pixels.data()));
        textureBytes_ += textureMemory(*textures_.back());
        const TextureHandle handle{static_cast<uint32_t>(textures_.size() - 1)};
        if (!name.empty()) textureNames_[name] = handle;
        return handle;
    }

    MaterialHandle AssetsImpl::addMaterial(const MaterialDesc& description, const std::string& name)
    {
        // A slot shows the user's texture, or a stand-in where there is none. A handle that is not ours is a mistake worth reporting.
        const auto slot = [&](TextureHandle handle, TextureHandle standIn, const char* what) -> const Rhi::Texture* {
            if (!handle.valid()) return textures_[standIn.index].get();
            if (handle.index >= textures_.size()) throw std::invalid_argument(std::string("The ") + what + " texture of the material is not a texture of these assets");
            return textures_[handle.index].get();
        };
        MaterialTextures textures;
        textures.baseColor = slot(description.baseColorTexture, plainColor_, "base colour");
        textures.metallicRoughness = slot(description.metallicRoughnessTexture, plainData_, "metallic-roughness");
        textures.normal = slot(description.normalTexture, plainNormal_, "normal");
        textures.emissive = slot(description.emissiveTexture, plainColor_, "emissive");
        textures.occlusion = slot(description.occlusionTexture, plainData_, "occlusion");

        materials_.push_back(std::make_unique<Material>(device_, *materialLayout_, description, textures));
        const MaterialHandle handle{static_cast<uint32_t>(materials_.size() - 1)};
        if (!name.empty()) materialNames_[name] = handle;
        return handle;
    }

    MaterialHandle AssetsImpl::addMaterial(const ImageData& baseColor, const std::string& name, const TextureOptions& options)
    {
        MaterialDesc description;
        description.baseColorTexture = addTexture(baseColor, ColorSpace::Srgb, {}, options);
        return addMaterial(description, name);
    }

    ModelHandle AssetsImpl::addModel(ModelData model)
    {
        models_.push_back(std::move(model));
        return ModelHandle{static_cast<uint32_t>(models_.size() - 1)};
    }

    const Mesh& AssetsImpl::mesh(MeshHandle handle) const
    {
        if (!handle.valid() || handle.index >= meshes_.size()) throw std::out_of_range("Invalid mesh handle");
        return *meshes_[handle.index];
    }

    const Material& AssetsImpl::material(MaterialHandle handle) const
    {
        if (!handle.valid() || handle.index >= materials_.size()) throw std::out_of_range("Invalid material handle");
        return *materials_[handle.index];
    }

    const Rhi::Texture& AssetsImpl::texture(TextureHandle handle) const
    {
        if (!handle.valid() || handle.index >= textures_.size()) throw std::out_of_range("Invalid texture handle");
        return *textures_[handle.index];
    }

    const ModelData& AssetsImpl::model(ModelHandle handle) const
    {
        if (!handle.valid() || handle.index >= models_.size()) throw std::out_of_range("Invalid model handle");
        return models_[handle.index];
    }

    // --- The public interface: every function catches, so no exception leaves the library ---------------------

    MeshHandle AssetsImpl::createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                                      const char* name)
    {
        thread_.check("Assets::createMesh");
        return guarded(MeshHandle{}, [&] {
            if (vertices == nullptr || indices == nullptr) throw std::invalid_argument("createMesh needs vertices and indices");
            MeshData data;
            data.vertices.assign(vertices, vertices + vertexCount);
            data.indices.assign(indices, indices + indexCount);
            return addMesh(data, textOf(name));
        });
    }

    TextureHandle AssetsImpl::createTexture(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, ColorSpace colorSpace, const char* name,
                                            const TextureOptions& options)
    {
        thread_.check("Assets::createTexture");
        return guarded(TextureHandle{}, [&] {
            if (rgbaPixels == nullptr) throw std::invalid_argument("createTexture needs pixels");
            ImageData image{width, height, {}};
            image.pixels.assign(rgbaPixels, rgbaPixels + rgbaByteCount(width, height));
            return addTexture(image, colorSpace, textOf(name), options);
        });
    }

    TextureHandle AssetsImpl::loadTexture(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options)
    {
        thread_.check("Assets::loadTexture");
        return guarded(TextureHandle{}, [&] {
            if (imagePath == nullptr) throw std::invalid_argument("loadTexture needs a path");
            const TextureHandle texture = addTexture(loadImage(imagePath), colorSpace, textOf(name), options);
            LENS_LOG(info, "Texture loaded: {}", imagePath);
            return texture;
        });
    }

    MaterialHandle AssetsImpl::createMaterial(const MaterialDesc& description, const char* name)
    {
        thread_.check("Assets::createMaterial");
        return guarded(MaterialHandle{}, [&] { return addMaterial(description, textOf(name)); });
    }

    MaterialHandle AssetsImpl::createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name,
                                              const TextureOptions& options)
    {
        thread_.check("Assets::createMaterial");
        return guarded(MaterialHandle{}, [&] {
            if (rgbaPixels == nullptr) throw std::invalid_argument("createMaterial needs pixels");
            ImageData image{width, height, {}};
            image.pixels.assign(rgbaPixels, rgbaPixels + rgbaByteCount(width, height));
            return addMaterial(image, textOf(name), options);
        });
    }

    MaterialHandle AssetsImpl::loadMaterial(const char* imagePath, const char* name, const TextureOptions& options)
    {
        thread_.check("Assets::loadMaterial");
        return guarded(MaterialHandle{}, [&] { return addMaterial(loadImage(imagePath), textOf(name), options); });
    }

    ModelHandle AssetsImpl::loadModel(const char* path)
    {
        thread_.check("Assets::loadModel");
        return guarded(ModelHandle{}, [&] {
            const ModelHandle model = addModel(importGltf(*this, path));
            LENS_LOG(info, "Model loaded: {} ({} parts)", path, modelPartCount(model));
            return model;
        });
    }

    MeshHandle AssetsImpl::findMesh(const char* name) const
    {
        const auto found = meshNames_.find(textOf(name));
        return found != meshNames_.end() ? found->second : MeshHandle{};
    }

    MaterialHandle AssetsImpl::findMaterial(const char* name) const
    {
        const auto found = materialNames_.find(textOf(name));
        return found != materialNames_.end() ? found->second : MaterialHandle{};
    }

    TextureHandle AssetsImpl::findTexture(const char* name) const
    {
        const auto found = textureNames_.find(textOf(name));
        return found != textureNames_.end() ? found->second : TextureHandle{};
    }

    size_t AssetsImpl::modelPartCount(ModelHandle handle) const
    {
        return guarded(size_t{0}, [&] { return model(handle).parts.size(); });
    }

    ModelPart AssetsImpl::modelPart(ModelHandle handle, size_t index) const
    {
        return guarded(ModelPart{"", {}, {}, {}}, [&] {
            const ModelData& data = model(handle);
            if (index >= data.parts.size()) throw std::out_of_range("Invalid model part index");
            const ModelPartData& part = data.parts[index];
            return ModelPart{part.name.c_str(), part.mesh, part.material, part.transform};
        });
    }

    // --- Environments -----------------------------------------------------------------------------------------

    EnvironmentHandle AssetsImpl::addSkyEnvironment(const SkyDesc& sky, const std::string& name)
    {
        environments_.push_back(std::make_unique<Environment>(device_, sky, name));
        const EnvironmentHandle handle{static_cast<uint32_t>(environments_.size() - 1)};
        if (!name.empty()) environmentNames_[name] = handle;
        return handle;
    }

    EnvironmentHandle AssetsImpl::addEnvironment(const HdrImage& image, float intensity, const std::string& name)
    {
        environments_.push_back(std::make_unique<Environment>(device_, image, intensity, name));
        const EnvironmentHandle handle{static_cast<uint32_t>(environments_.size() - 1)};
        if (!name.empty()) environmentNames_[name] = handle;
        return handle;
    }

    Environment* AssetsImpl::environment(EnvironmentHandle handle) const noexcept
    {
        Environment* found = handle.valid() && handle.index < environments_.size() ? environments_[handle.index].get() : nullptr;
        return found;
    }

    EnvironmentHandle AssetsImpl::createSkyEnvironment(const SkyDesc& sky, const char* name)
    {
        thread_.check("Assets::createSkyEnvironment");
        return guarded(EnvironmentHandle{}, [&] { return addSkyEnvironment(sky, textOf(name)); });
    }

    EnvironmentHandle AssetsImpl::loadEnvironment(const char* hdrPath, float intensity, const char* name)
    {
        thread_.check("Assets::loadEnvironment");
        return guarded(EnvironmentHandle{}, [&] {
            if (hdrPath == nullptr) throw std::invalid_argument("loadEnvironment needs a path");
            const EnvironmentHandle environment = addEnvironment(loadHdrImage(hdrPath), intensity, textOf(name));
            LENS_LOG(info, "Environment loaded: {}", hdrPath);
            return environment;
        });
    }

    EnvironmentHandle AssetsImpl::findEnvironment(const char* name) const
    {
        const auto found = environmentNames_.find(textOf(name));
        return found != environmentNames_.end() ? found->second : EnvironmentHandle{};
    }

} // Lens::Internal
