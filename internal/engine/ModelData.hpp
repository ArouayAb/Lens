#pragma once

#include <lens/Handles.hpp>
#include <lens/core/Math.hpp>
#include <string>
#include <vector>

namespace Lens::Internal {

    // One drawable piece of an imported model: a mesh, its material, and where it sits in the model.
    struct ModelPartData {
        std::string name;
        MeshHandle mesh;
        MaterialHandle material;
        Mat4 transform; // placement inside the model (the node's world matrix in the file)
    };

    // The result of importing a file. It only refers to meshes and materials owned by the assets; the same model
    // can be placed in a scene any number of times.
    struct ModelData {
        std::string name;
        std::vector<ModelPartData> parts;
    };

} // Lens::Internal
