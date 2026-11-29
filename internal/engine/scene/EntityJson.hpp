#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <lens/Handles.hpp>

namespace Lens::Internal {

    class SceneImpl;
    class AssetsImpl;
    class EntityTypeRegistry;

    // One description of an entity: the entry of a scene file (docs/entities.md). The scene loader reads it, this writes it, and the inspection server's `world.get`, `world.set` and `world.spawn` use both, so that
    // what a part looks like is written down once.
    struct EntityEntry {
        nlohmann::json json;                  // {"name", "parent", "transform", "mesh", "material", "camera", "pointLight", ...}: only the parts the entity has
        std::vector<std::string> unnamed;     // what the entity has but a file cannot name: a mesh, a material or a sound that was made with no name
    };

    // The entity as an entry of a scene file. A behaviour is told by its type ("type") only: its own settings are not kept by the engine in a form it can write.
    [[nodiscard]] EntityEntry entityToJson(const SceneImpl& scene, const AssetsImpl& assets, EntityId entity);

    // The settings of the scene as a whole, as a scene file has them: {"ambient": [r, g, b], "fog": {color, density, start, heightFalloff}}.
    [[nodiscard]] nlohmann::json sceneSettingsJson(const SceneImpl& scene);

    // Makes an entity from an entry, as the loader does for each entry of a file (the parent, if there is one, is named and must exist). Throws std::runtime_error, saying what is wrong.
    [[nodiscard]] EntityId spawnEntity(const nlohmann::json& entry, SceneImpl& scene, AssetsImpl& assets, const EntityTypeRegistry& types);

    // Changes an entity by a merge patch (RFC 7386) of its entry: a member that is an object is merged into the part, a member that is `null` takes the part away, and anything else replaces it. The result is read by the
    // loader's own readers, so what a file refuses is refused here too, and nothing is changed when the patch is refused. The name, the parent and the type cannot be changed this way. Throws std::runtime_error.
    void patchEntity(const nlohmann::json& patch, EntityId entity, SceneImpl& scene, AssetsImpl& assets, const EntityTypeRegistry& types);

} // Lens::Internal
