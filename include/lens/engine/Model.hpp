#pragma once

#include <glm/glm.hpp>
#include <lens/engine/Handle.hpp>
#include <string>
#include <vector>

namespace Lens::Engine {

    // One drawable piece of an imported model: a mesh, its material, and where it sits in the model.
    struct ModelPart {
        std::string name;
        MeshHandle mesh;
        MaterialHandle material;
        glm::mat4 transform{1.0f}; // placement inside the model (the node's world matrix in the file)
    };

    // The result of importing a file. It only refers to meshes and materials owned by Assets; the same model
    // can be placed in a scene any number of times.
    struct Model {
        std::string name;
        std::vector<ModelPart> parts;
    };

} // Lens::Engine
