#pragma once

#include <filesystem>
#include "engine/ModelData.hpp"

namespace Lens::Internal {

    class AssetsImpl;

    // Reads a glTF 2.0 file and adds its meshes and materials to the assets.
    // Supported: triangle meshes with positions, normals and one UV set, base colour textures (external files or
    // embedded in a .glb) and base colour factors, node transforms. Not supported yet: skins, animations,
    // cameras, lights, other texture slots, images stored as data: URIs.
    [[nodiscard]] ModelData importGltf(AssetsImpl& assets, const std::filesystem::path& path);

} // Lens::Internal
