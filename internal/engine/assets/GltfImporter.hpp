#pragma once

#include <filesystem>
#include <lens/assets/Assets.hpp>
#include <string>
#include <vector>
#include "engine/assets/ModelData.hpp"
#include "engine/assets/TextureSource.hpp"

namespace Lens::Internal {

    class AssetsImpl;

    // A glTF file read and decoded and nothing more: the meshes, the pictures (decoded, not uploaded), the materials with the pictures they use named by index, and the nodes. Making it
    // takes no part of the assets or the graphics device, so it can be done on a worker thread; `commitGltf` then makes the assets from it, on the engine's thread.
    struct PreparedTexture {
        TextureSource source;
        ColorSpace colorSpace{ColorSpace::Srgb};
        TextureOptions options;
    };

    struct PreparedMaterial {
        MaterialDesc description; // without its textures: the handles are made when the model is
        int baseColorTexture{-1}; // indices in PreparedModel::textures, or -1
        int metallicRoughnessTexture{-1};
        int normalTexture{-1};
        int occlusionTexture{-1};
        int emissiveTexture{-1};
    };

    struct PreparedPart {
        std::string name;
        int mesh{-1}; // index in PreparedModel::meshes
        int material{-1};
        Mat4 transform;
    };

    struct PreparedModel {
        std::string name;
        std::vector<ModelNodeData> nodes;
        std::vector<PreparedPart> parts;
        std::vector<MeshData> meshes;
        std::vector<PreparedMaterial> materials;
        std::vector<PreparedTexture> textures;
    };

    // Reads and decodes a glTF 2.0 file. Throws a message that names the file when it cannot. Touches no engine state: safe on any thread.
    // With `readTextures` off the pictures are not read (the materials have none): for what only needs the meshes, like the tool that makes the levels of detail. If a file of mesh levels (MeshLodFile.hpp)
    // is beside the model and fits it, the meshes have their levels.
    [[nodiscard]] PreparedModel prepareGltf(const std::filesystem::path& path, bool readTextures = true);

    // Makes the assets of a prepared model (on the engine's thread). What it makes is given back if it fails.
    [[nodiscard]] ModelData commitGltf(AssetsImpl& assets, PreparedModel&& prepared);

    // Reads a glTF 2.0 file and adds its meshes and materials to the assets (prepareGltf, then commitGltf).
    // Supported: triangle meshes with positions, normals and one UV set, base colour textures (external files or
    // embedded in a .glb) and base colour factors, node transforms. Not supported yet: skins, animations,
    // cameras, lights, other texture slots, images stored as data: URIs.
    [[nodiscard]] ModelData importGltf(AssetsImpl& assets, const std::filesystem::path& path);

} // Lens::Internal
