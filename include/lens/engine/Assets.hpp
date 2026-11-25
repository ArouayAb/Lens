#pragma once

#include <filesystem>
#include <lens/common/Geometry.hpp>
#include <lens/common/Immovable.hpp>
#include <lens/engine/Handle.hpp>
#include <lens/engine/Material.hpp>
#include <lens/engine/Mesh.hpp>
#include <lens/engine/Model.hpp>
#include <lens/rhi/Device.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Lens::Engine {

    // Owns everything loaded from files or created in code: meshes and materials live on the GPU as long as
    // this object lives. Entities refer to them through handles. The device must outlive the assets.
    class Assets : Immovable {
    public:
        explicit Assets(Rhi::Device& device);

        [[nodiscard]] MeshHandle addMesh(const MeshData& data);
        // Creates a material from a base colour image.
        [[nodiscard]] MaterialHandle addMaterial(const ImageData& baseColor);

        // The same, but also registers a name so scene files can refer to the asset ("cube", "checker", ...).
        // Registering a name twice replaces the earlier one.
        MeshHandle addMesh(const std::string& name, const MeshData& data);
        MaterialHandle addMaterial(const std::string& name, const ImageData& baseColor);
        // Invalid handle if there is no asset with that name.
        [[nodiscard]] MeshHandle findMesh(const std::string& name) const;
        [[nodiscard]] MaterialHandle findMaterial(const std::string& name) const;
        // Built in: mesh "cube"; materials "white" (the default) and "checker".
        // A plain white material, used when an entity has none.
        [[nodiscard]] MaterialHandle defaultMaterial() const noexcept { return defaultMaterial_; }

        [[nodiscard]] const Mesh& mesh(MeshHandle handle) const;
        [[nodiscard]] const Material& material(MaterialHandle handle) const;
        [[nodiscard]] size_t meshCount() const noexcept { return meshes_.size(); }
        [[nodiscard]] size_t materialCount() const noexcept { return materials_.size(); }

        // The layout every material's bind group follows (set 1 of the mesh shader).
        [[nodiscard]] const Rhi::BindGroupLayout& materialLayout() const noexcept { return *materialLayout_; }

        // Imports a glTF 2.0 file (.gltf with its buffers and images next to it, or a single .glb).
        // Every node that has a mesh becomes a part of the model.
        [[nodiscard]] Model loadModel(const std::filesystem::path& path);

    private:
        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> materialLayout_;
        std::vector<std::unique_ptr<Mesh>> meshes_;
        std::vector<std::unique_ptr<Material>> materials_;
        std::unordered_map<std::string, MeshHandle> meshNames_;
        std::unordered_map<std::string, MaterialHandle> materialNames_;
        MaterialHandle defaultMaterial_;
    };

} // Lens::Engine
