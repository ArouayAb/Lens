#include <lens/engine/Assets.hpp>

#include <stdexcept>
#include <lens/engine/GltfImporter.hpp>

namespace Lens::Engine {

    Assets::Assets(Rhi::Device& device) : device_(device)
    {
        materialLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
        }});

        const ImageData white{1, 1, {255, 255, 255, 255}};
        defaultMaterial_ = addMaterial("white", white);
        addMesh("cube", makeCube());
        addMaterial("checker", makeCheckerboard());
    }

    MeshHandle Assets::addMesh(const std::string& name, const MeshData& data)
    {
        const MeshHandle handle = addMesh(data);
        meshNames_[name] = handle;
        return handle;
    }

    MaterialHandle Assets::addMaterial(const std::string& name, const ImageData& baseColor)
    {
        const MaterialHandle handle = addMaterial(baseColor);
        materialNames_[name] = handle;
        return handle;
    }

    MeshHandle Assets::findMesh(const std::string& name) const
    {
        const auto found = meshNames_.find(name);
        return found != meshNames_.end() ? found->second : MeshHandle{};
    }

    MaterialHandle Assets::findMaterial(const std::string& name) const
    {
        const auto found = materialNames_.find(name);
        return found != materialNames_.end() ? found->second : MaterialHandle{};
    }

    MeshHandle Assets::addMesh(const MeshData& data)
    {
        meshes_.push_back(std::make_unique<Mesh>(device_, data));
        return MeshHandle{static_cast<uint32_t>(meshes_.size() - 1)};
    }

    MaterialHandle Assets::addMaterial(const ImageData& baseColor)
    {
        materials_.push_back(std::make_unique<Material>(device_, *materialLayout_, baseColor));
        return MaterialHandle{static_cast<uint32_t>(materials_.size() - 1)};
    }

    const Mesh& Assets::mesh(MeshHandle handle) const
    {
        if (!handle.valid() || handle.index >= meshes_.size()) {
            throw std::out_of_range("Invalid mesh handle");
        }
        return *meshes_[handle.index];
    }

    const Material& Assets::material(MaterialHandle handle) const
    {
        if (!handle.valid() || handle.index >= materials_.size()) {
            throw std::out_of_range("Invalid material handle");
        }
        return *materials_[handle.index];
    }

    Model Assets::loadModel(const std::filesystem::path& path)
    {
        return importGltf(*this, path);
    }

} // Lens::Engine
