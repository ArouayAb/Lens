#include "engine/AssetsImpl.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "engine/GltfImporter.hpp"
#include "engine/Tangents.hpp"
#include "platform/ImageIO.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    AssetsImpl::AssetsImpl(Rhi::Device& device) : device_(device)
    {
        LENS_LOG_BEGIN(info, "AssetsImpl::AssetsImpl", device);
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
        LENS_LOG_END(info, "AssetsImpl::AssetsImpl");
    }

    MeshHandle AssetsImpl::addMesh(const MeshData& data, const std::string& name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::addMesh", data, name);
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
        { LENS_LOG_END(debug, "AssetsImpl::addMesh", handle); return handle; }
    }

    TextureHandle AssetsImpl::addTexture(const ImageData& image, ColorSpace colorSpace, const std::string& name, const TextureOptions& options)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::addTexture", image, colorSpace, name, options);
        if (image.width == 0 || image.height == 0 || image.pixels.size() != static_cast<size_t>(image.width) * image.height * 4) {
            throw std::invalid_argument("A texture image needs 4 bytes per pixel");
        }
        textures_.push_back(device_.createTexture(textureDesc(image, options, colorSpace), image.pixels.data()));
        textureBytes_ += textureMemory(*textures_.back());
        const TextureHandle handle{static_cast<uint32_t>(textures_.size() - 1)};
        if (!name.empty()) textureNames_[name] = handle;
        { LENS_LOG_END(debug, "AssetsImpl::addTexture", handle); return handle; }
    }

    MaterialHandle AssetsImpl::addMaterial(const MaterialDesc& description, const std::string& name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::addMaterial", description, name);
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
        { LENS_LOG_END(debug, "AssetsImpl::addMaterial", handle); return handle; }
    }

    MaterialHandle AssetsImpl::addMaterial(const ImageData& baseColor, const std::string& name, const TextureOptions& options)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::addMaterial", baseColor, name, options);
        MaterialDesc description;
        description.baseColorTexture = addTexture(baseColor, ColorSpace::Srgb, {}, options);
        LENS_RETURN(debug, "AssetsImpl::addMaterial", addMaterial(description, name));
    }

    ModelHandle AssetsImpl::addModel(ModelData model)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::addModel", model);
        models_.push_back(std::move(model));
        LENS_RETURN(debug, "AssetsImpl::addModel", ModelHandle{static_cast<uint32_t>(models_.size() - 1)});
    }

    const Mesh& AssetsImpl::mesh(MeshHandle handle) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::mesh", handle);
        if (!handle.valid() || handle.index >= meshes_.size()) throw std::out_of_range("Invalid mesh handle");
        LENS_RETURN(debug, "AssetsImpl::mesh", *meshes_[handle.index]);
    }

    const Material& AssetsImpl::material(MaterialHandle handle) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::material", handle);
        if (!handle.valid() || handle.index >= materials_.size()) throw std::out_of_range("Invalid material handle");
        LENS_RETURN(debug, "AssetsImpl::material", *materials_[handle.index]);
    }

    const Rhi::Texture& AssetsImpl::texture(TextureHandle handle) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::texture", handle);
        if (!handle.valid() || handle.index >= textures_.size()) throw std::out_of_range("Invalid texture handle");
        LENS_RETURN(debug, "AssetsImpl::texture", *textures_[handle.index]);
    }

    const ModelData& AssetsImpl::model(ModelHandle handle) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::model", handle);
        if (!handle.valid() || handle.index >= models_.size()) throw std::out_of_range("Invalid model handle");
        LENS_RETURN(debug, "AssetsImpl::model", models_[handle.index]);
    }

    // --- The public interface: every function catches, so no exception leaves the library ---------------------

    MeshHandle AssetsImpl::createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                                      const char* name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::createMesh", vertices, vertexCount, indices, indexCount, name);
        LENS_RETURN(debug, "AssetsImpl::createMesh", guarded(MeshHandle{}, [&] {
            if (vertices == nullptr || indices == nullptr) throw std::invalid_argument("createMesh needs vertices and indices");
            MeshData data;
            data.vertices.assign(vertices, vertices + vertexCount);
            data.indices.assign(indices, indices + indexCount);
            return addMesh(data, name != nullptr ? name : "");
        }));
    }

    TextureHandle AssetsImpl::createTexture(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, ColorSpace colorSpace, const char* name,
                                            const TextureOptions& options)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::createTexture", width, height, rgbaPixels, colorSpace, name, options);
        LENS_RETURN(debug, "AssetsImpl::createTexture", guarded(TextureHandle{}, [&] {
            if (rgbaPixels == nullptr) throw std::invalid_argument("createTexture needs pixels");
            ImageData image{width, height, {}};
            image.pixels.assign(rgbaPixels, rgbaPixels + static_cast<size_t>(width) * height * 4);
            return addTexture(image, colorSpace, name != nullptr ? name : "", options);
        }));
    }

    TextureHandle AssetsImpl::loadTexture(const char* imagePath, ColorSpace colorSpace, const char* name, const TextureOptions& options)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::loadTexture", imagePath, colorSpace, name, options);
        LENS_RETURN(debug, "AssetsImpl::loadTexture", guarded(TextureHandle{}, [&] {
            if (imagePath == nullptr) throw std::invalid_argument("loadTexture needs a path");
            return addTexture(loadImage(imagePath), colorSpace, name != nullptr ? name : "", options);
        }));
    }

    MaterialHandle AssetsImpl::createMaterial(const MaterialDesc& description, const char* name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::createMaterial", description, name);
        LENS_RETURN(debug, "AssetsImpl::createMaterial", guarded(MaterialHandle{}, [&] { return addMaterial(description, name != nullptr ? name : ""); }));
    }

    MaterialHandle AssetsImpl::createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name,
                                              const TextureOptions& options)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::createMaterial", width, height, rgbaPixels, name, options);
        LENS_RETURN(debug, "AssetsImpl::createMaterial", guarded(MaterialHandle{}, [&] {
            if (rgbaPixels == nullptr) throw std::invalid_argument("createMaterial needs pixels");
            ImageData image{width, height, {}};
            image.pixels.assign(rgbaPixels, rgbaPixels + static_cast<size_t>(width) * height * 4);
            return addMaterial(image, name != nullptr ? name : "", options);
        }));
    }

    MaterialHandle AssetsImpl::loadMaterial(const char* imagePath, const char* name, const TextureOptions& options)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::loadMaterial", imagePath, name, options);
        LENS_RETURN(debug, "AssetsImpl::loadMaterial", guarded(MaterialHandle{}, [&] { return addMaterial(loadImage(imagePath), name != nullptr ? name : "", options); }));
    }

    ModelHandle AssetsImpl::loadModel(const char* path)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::loadModel", path);
        LENS_RETURN(debug, "AssetsImpl::loadModel", guarded(ModelHandle{}, [&] { return addModel(importGltf(*this, path)); }));
    }

    MeshHandle AssetsImpl::findMesh(const char* name) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::findMesh", name);
        const auto found = meshNames_.find(name != nullptr ? name : "");
        LENS_RETURN(debug, "AssetsImpl::findMesh", found != meshNames_.end() ? found->second : MeshHandle{});
    }

    MaterialHandle AssetsImpl::findMaterial(const char* name) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::findMaterial", name);
        const auto found = materialNames_.find(name != nullptr ? name : "");
        LENS_RETURN(debug, "AssetsImpl::findMaterial", found != materialNames_.end() ? found->second : MaterialHandle{});
    }

    TextureHandle AssetsImpl::findTexture(const char* name) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::findTexture", name);
        const auto found = textureNames_.find(name != nullptr ? name : "");
        LENS_RETURN(debug, "AssetsImpl::findTexture", found != textureNames_.end() ? found->second : TextureHandle{});
    }

    size_t AssetsImpl::modelPartCount(ModelHandle handle) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::modelPartCount", handle);
        LENS_RETURN(debug, "AssetsImpl::modelPartCount", guarded(size_t{0}, [&] { return model(handle).parts.size(); }));
    }

    ModelPart AssetsImpl::modelPart(ModelHandle handle, size_t index) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::modelPart", handle, index);
        LENS_RETURN(debug, "AssetsImpl::modelPart", guarded(ModelPart{"", {}, {}, {}}, [&] {
            const ModelData& data = model(handle);
            if (index >= data.parts.size()) throw std::out_of_range("Invalid model part index");
            const ModelPartData& part = data.parts[index];
            return ModelPart{part.name.c_str(), part.mesh, part.material, part.transform};
        }));
    }

    // --- Environments -----------------------------------------------------------------------------------------

    EnvironmentHandle AssetsImpl::addSkyEnvironment(const SkyDesc& sky, const std::string& name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::addSkyEnvironment", sky, name);
        environments_.push_back(std::make_unique<Environment>(device_, sky, name));
        const EnvironmentHandle handle{static_cast<uint32_t>(environments_.size() - 1)};
        if (!name.empty()) environmentNames_[name] = handle;
        LENS_RETURN(debug, "AssetsImpl::addSkyEnvironment", handle);
    }

    EnvironmentHandle AssetsImpl::addEnvironment(const HdrImage& image, float intensity, const std::string& name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::addEnvironment", image, intensity, name);
        environments_.push_back(std::make_unique<Environment>(device_, image, intensity, name));
        const EnvironmentHandle handle{static_cast<uint32_t>(environments_.size() - 1)};
        if (!name.empty()) environmentNames_[name] = handle;
        LENS_RETURN(debug, "AssetsImpl::addEnvironment", handle);
    }

    Environment* AssetsImpl::environment(EnvironmentHandle handle) const noexcept
    {
        LENS_LOG_BEGIN(trace, "AssetsImpl::environment", handle);
        Environment* found = handle.valid() && handle.index < environments_.size() ? environments_[handle.index].get() : nullptr;
        LENS_RETURN(trace, "AssetsImpl::environment", found);
    }

    EnvironmentHandle AssetsImpl::createSkyEnvironment(const SkyDesc& sky, const char* name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::createSkyEnvironment", sky, name);
        LENS_RETURN(debug, "AssetsImpl::createSkyEnvironment", guarded(EnvironmentHandle{}, [&] { return addSkyEnvironment(sky, name != nullptr ? name : ""); }));
    }

    EnvironmentHandle AssetsImpl::loadEnvironment(const char* hdrPath, float intensity, const char* name)
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::loadEnvironment", hdrPath, intensity, name);
        LENS_RETURN(debug, "AssetsImpl::loadEnvironment", guarded(EnvironmentHandle{}, [&] {
            if (hdrPath == nullptr) throw std::invalid_argument("loadEnvironment needs a path");
            return addEnvironment(loadHdrImage(hdrPath), intensity, name != nullptr ? name : "");
        }));
    }

    EnvironmentHandle AssetsImpl::findEnvironment(const char* name) const
    {
        LENS_LOG_BEGIN(debug, "AssetsImpl::findEnvironment", name);
        const auto found = environmentNames_.find(name != nullptr ? name : "");
        LENS_RETURN(debug, "AssetsImpl::findEnvironment", found != environmentNames_.end() ? found->second : EnvironmentHandle{});
    }

} // Lens::Internal
