#pragma once

#include <entt/entt.hpp>
#include <lens/engine/Components.hpp>
#include <lens/engine/Model.hpp>
#include <string>
#include <vector>

namespace Lens::Engine {

    // An entity is just an id. What it is and does comes from the components attached to it.
    using Entity = entt::entity;
    inline constexpr Entity NullEntity = entt::null; // "no entity"

    // All entities of a world. Built on EnTT's entity-component registry; `registry()` gives direct access for
    // systems that loop over components, e.g. registry().view<Transform, MeshRenderer>().
    class Scene {
    public:
        // Creates an entity with a Name and a Transform.
        Entity createEntity(std::string name = {}, const Transform& transform = {});
        void destroyEntity(Entity entity);
        // Scripts should use this to remove entities, their own included: the entity disappears when all scripts
        // have run this frame, not while one of them is still executing.
        void queueDestroy(Entity entity) { pendingDestroy_.push_back(entity); }
        void flushDestroyed();
        [[nodiscard]] bool valid(Entity entity) const { return registry_.valid(entity); }
        [[nodiscard]] size_t entityCount() const { return registry_.view<Name>().size(); }

        // The first entity with this name, or NullEntity.
        [[nodiscard]] Entity find(const std::string& name) const;

        template<typename Component, typename... Args>
        Component& add(Entity entity, Args&&... args)
        {
            return registry_.emplace_or_replace<Component>(entity, std::forward<Args>(args)...);
        }
        template<typename Component>
        [[nodiscard]] Component& get(Entity entity) { return registry_.get<Component>(entity); }
        template<typename Component>
        [[nodiscard]] const Component& get(Entity entity) const { return registry_.get<Component>(entity); }
        template<typename Component>
        [[nodiscard]] Component* tryGet(Entity entity) { return registry_.try_get<Component>(entity); }
        template<typename Component>
        [[nodiscard]] bool has(Entity entity) const { return registry_.all_of<Component>(entity); }

        // The camera the renderer looks through. The entity needs a Transform and a CameraComponent.
        void setActiveCamera(Entity entity) { activeCamera_ = entity; }
        [[nodiscard]] Entity activeCamera() const { return activeCamera_; }

        // Creates one entity per part of the model, placed relative to `root`. Returns the new entities.
        std::vector<Entity> instantiate(const Model& model, const Transform& root = {});

        [[nodiscard]] entt::registry& registry() noexcept { return registry_; }
        [[nodiscard]] const entt::registry& registry() const noexcept { return registry_; }

    private:
        entt::registry registry_;
        Entity activeCamera_{entt::null};
        std::vector<Entity> pendingDestroy_;
    };

} // Lens::Engine
