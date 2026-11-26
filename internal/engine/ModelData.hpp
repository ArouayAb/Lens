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

    // The result of importing a file: what to place, and what the model keeps alive. The same model can be placed in a scene any number of times.
    // `meshes` and `materials` are the assets the import made, each once (several parts can share one); the model holds the reference to them that the
    // import made, and gives it back when the model is released.
    struct ModelData {
        std::string name;
        std::vector<ModelPartData> parts;
        std::vector<MeshHandle> meshes;
        std::vector<MaterialHandle> materials;
    };

} // Lens::Internal
