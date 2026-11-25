#pragma once

#include <filesystem>

namespace Lens::Internal {

    class SceneImpl;
    class AssetsImpl;
    class ScriptRegistryImpl;

    // Fills a scene from a JSON file. See docs/scripting.md for the format; in short:
    //
    //   { "materials": [ { "name": "wood", "image": "textures/wood.png" } ],
    //     "models":    [ { "file": "models/tree.gltf", "transform": { "position": [0, 0, 0] } } ],
    //     "entities":  [ { "name": "Crate", "mesh": "cube", "material": "wood",
    //                      "transform": { "position": [0, 1, 0], "rotation": [0, 45, 0], "scale": 2 },
    //                      "scripts": [ { "type": "Spin", "speed": 90 } ] } ] }
    //
    // Paths are relative to the scene file. Throws std::runtime_error naming the file and what is wrong.
    // Returns the number of entities created.
    size_t loadSceneFile(const std::filesystem::path& path, SceneImpl& scene, AssetsImpl& assets, const ScriptRegistryImpl& scripts);

} // Lens::Internal
