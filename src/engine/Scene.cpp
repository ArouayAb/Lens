#include <lens/engine/Scene.hpp>

namespace Lens::Engine {

    Entity Scene::createEntity(std::string name, const Transform& transform)
    {
        const Entity entity = registry_.create();
        registry_.emplace<Name>(entity, std::move(name));
        registry_.emplace<Transform>(entity, transform);
        return entity;
    }

    void Scene::destroyEntity(Entity entity)
    {
        if (activeCamera_ == entity) {
            activeCamera_ = entt::null;
        }
        registry_.destroy(entity);
    }

    void Scene::flushDestroyed()
    {
        // Destroying an entity can queue more destruction (a script's destructor, for instance): loop until empty.
        while (!pendingDestroy_.empty()) {
            const std::vector<Entity> batch = std::move(pendingDestroy_);
            pendingDestroy_.clear();
            for (const Entity entity : batch) {
                if (registry_.valid(entity)) {
                    destroyEntity(entity);
                }
            }
        }
    }

    Entity Scene::find(const std::string& name) const
    {
        for (const auto [entity, entityName] : registry_.view<const Name>().each()) {
            if (entityName.value == name) {
                return entity;
            }
        }
        return entt::null;
    }

    std::vector<Entity> Scene::instantiate(const Model& model, const Transform& root)
    {
        const glm::mat4 rootMatrix = root.matrix();

        std::vector<Entity> created;
        for (const ModelPart& part : model.parts) {
            const Entity entity = createEntity(part.name, Transform::fromMatrix(rootMatrix * part.transform));
            add<MeshRenderer>(entity, MeshRenderer{part.mesh, part.material});
            created.push_back(entity);
        }
        return created;
    }

} // Lens::Engine
