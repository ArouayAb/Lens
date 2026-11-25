#include "engine/AssetsImpl.hpp"

#include <stdexcept>
#include "engine/GltfImporter.hpp"
#include "platform/ImageIO.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    AssetsImpl::AssetsImpl(Rhi::Device& device) : device_(device)
    {
        materialLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
        }});

        white_ = addMaterial(ImageData{1, 1, {255, 255, 255, 255}}, "white");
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
        meshes_.push_back(std::make_unique<Mesh>(device_, data));
        meshBytes_ += meshes_.back()->bytes();
        const MeshHandle handle{static_cast<uint32_t>(meshes_.size() - 1)};
        if (!name.empty()) meshNames_[name] = handle;
        return handle;
    }

    MaterialHandle AssetsImpl::addMaterial(const ImageData& baseColor, const std::string& name, const TextureOptions& options)
    {
        if (baseColor.width == 0 || baseColor.height == 0 ||
            baseColor.pixels.size() != static_cast<size_t>(baseColor.width) * baseColor.height * 4) {
            throw std::invalid_argument("A material image needs 4 bytes per pixel");
        }
        materials_.push_back(std::make_unique<Material>(device_, *materialLayout_, baseColor, options));
        textureBytes_ += materials_.back()->textureBytes();
        const MaterialHandle handle{static_cast<uint32_t>(materials_.size() - 1)};
        if (!name.empty()) materialNames_[name] = handle;
        return handle;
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

    const ModelData& AssetsImpl::model(ModelHandle handle) const
    {
        if (!handle.valid() || handle.index >= models_.size()) throw std::out_of_range("Invalid model handle");
        return models_[handle.index];
    }

    // --- The public interface: every function catches, so no exception leaves the library ---------------------

    MeshHandle AssetsImpl::createMesh(const Vertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount,
                                      const char* name)
    {
        return guarded(MeshHandle{}, [&] {
            if (vertices == nullptr || indices == nullptr) throw std::invalid_argument("createMesh needs vertices and indices");
            MeshData data;
            data.vertices.assign(vertices, vertices + vertexCount);
            data.indices.assign(indices, indices + indexCount);
            return addMesh(data, name != nullptr ? name : "");
        });
    }

    MaterialHandle AssetsImpl::createMaterial(uint32_t width, uint32_t height, const uint8_t* rgbaPixels, const char* name,
                                              const TextureOptions& options)
    {
        return guarded(MaterialHandle{}, [&] {
            if (rgbaPixels == nullptr) throw std::invalid_argument("createMaterial needs pixels");
            ImageData image{width, height, {}};
            image.pixels.assign(rgbaPixels, rgbaPixels + static_cast<size_t>(width) * height * 4);
            return addMaterial(image, name != nullptr ? name : "", options);
        });
    }

    MaterialHandle AssetsImpl::loadMaterial(const char* imagePath, const char* name, const TextureOptions& options)
    {
        return guarded(MaterialHandle{}, [&] { return addMaterial(loadImage(imagePath), name != nullptr ? name : "", options); });
    }

    ModelHandle AssetsImpl::loadModel(const char* path)
    {
        return guarded(ModelHandle{}, [&] { return addModel(importGltf(*this, path)); });
    }

    MeshHandle AssetsImpl::findMesh(const char* name) const
    {
        const auto found = meshNames_.find(name != nullptr ? name : "");
        return found != meshNames_.end() ? found->second : MeshHandle{};
    }

    MaterialHandle AssetsImpl::findMaterial(const char* name) const
    {
        const auto found = materialNames_.find(name != nullptr ? name : "");
        return found != materialNames_.end() ? found->second : MaterialHandle{};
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

} // Lens::Internal
