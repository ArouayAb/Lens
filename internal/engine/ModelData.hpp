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
        Mat4 transform; // placement inside the model (the node's world matrix in the file, which is the product of the locals of its nodes)
    };

    // One node of an imported file: a place in the hierarchy, with the meshes it carries (none for an empty node).
    struct ModelNodeData {
        std::string name;
        int parent{-1};          // index in ModelData::nodes (always smaller than this node's own), or -1 for a root of the file
        Mat4 local;              // placement relative to the parent node
        std::vector<size_t> parts; // indices in ModelData::parts of the meshes this node carries
    };

    // The result of importing a file: what to place, and what the model keeps alive. The same model can be placed in a scene any number of times.
    // `meshes` and `materials` are the assets the import made, each once (several parts can share one); the model holds the reference to them that the
    // import made, and gives it back when the model is released.
    struct ModelData {
        std::string name;
        std::vector<ModelPartData> parts;
        std::vector<ModelNodeData> nodes; // parents before children
        std::vector<MeshHandle> meshes;
        std::vector<MaterialHandle> materials;
    };

} // Lens::Internal
