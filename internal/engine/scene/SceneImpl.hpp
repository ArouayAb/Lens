#pragma once

#include <entt/entt.hpp>
#include <lens/scene/Scene.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include <vector>
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    class AssetsImpl;
    class EntityTypeRegistry;

    // A name, kept as a part of every entity.
    struct Name {
        std::string value;
    };

    // Where an entity is in the hierarchy. Made when an entity gets a parent or a child; an entity without one is a root with no children.
    struct Hierarchy {
        EntityId parent{NullEntityId};
        std::vector<EntityId> children; // in the order they were added
    };

    // Frees an entity object the way it asks: through Entity::release(), which runs in the module that made it.
    struct EntityReleaser {
        void operator()(Entity* object) const noexcept { object->release(); }
    };

    // The object that gives one entity its behaviour (a type derived from Entity). Move-only: the object is unique, and is released when this goes.
    struct EntityObject {
        std::string type; // the registered name, or "" for an object made from code
        std::unique_ptr<Entity, EntityReleaser> object;
        bool started{false};    // onStart has been called
        bool destroying{false}; // onDestroy has been called

        EntityObject() = default;
        EntityObject(std::string typeName, Entity* instance) : type(std::move(typeName)), object(instance) {}
    };

    // The Scene interface on top of EnTT. EnTT is only known in here: the rest of Lens sees the Scene interface,
    // your program sees it too.
    class SceneImpl final : public Scene, Immovable {
    public:
        SceneImpl(AssetsImpl& assets, EntityTypeRegistry& types);
        ~SceneImpl();

        // --- engine-internal ---------------------------------------------------------------------------------
        [[nodiscard]] entt::registry& registry() noexcept { return registry_; }
        [[nodiscard]] const entt::registry& registry() const noexcept { return registry_; }
        // Where the entity is in the world (see Scene::worldMatrix), for the renderer, which walks the registry with EnTT's own handles.
        [[nodiscard]] Mat4 worldMatrixOf(entt::entity entity) const;
        [[nodiscard]] std::vector<EntityId> entitiesWithObjects() const;
        [[nodiscard]] bool objectNeedsStart(EntityId entity) const;
        void markObjectStarted(EntityId entity);
        // What the entities' hooks see of the frame (the input, the time).
        void setFrame(const Input& input, double deltaTime, double time);
        // The actions the entities see (Entity::actions). Optional: a scene made without them (tests) has none.
        void setActions(const Actions* actions) { services_.actions = actions; }
        // The physics the entities see (Entity::physics) and the length of a fixed step (Entity::fixedDeltaTime).
        void setPhysics(Physics* physics, double fixedDeltaTime)
        {
            services_.physics = physics;
            services_.fixedDeltaTime = fixedDeltaTime;
        }
        // The profiler the entities see (Entity::profiler). Optional like the actions: a scene made without one (tests) has none.
        void setProfiler(Profiler* profiler) { services_.profiler = profiler; }
        void flushDestroyed(); // applies destroyLater()

        // --- Scene interface ---------------------------------------------------------------------------------
        EntityId createEntity(const char* name) override;
        void destroy(EntityId entity) override;
        void destroyLater(EntityId entity) override;
        bool exists(EntityId entity) const override;
        EntityId find(const char* name) const override;
        const char* name(EntityId entity) const override;
        size_t entityCount() const override;
        void forEach(EntityCallback callback, void* userData) const override;

        bool setParent(EntityId child, EntityId parent, bool keepWorld) override;
        EntityId parent(EntityId entity) const override;
        size_t childCount(EntityId entity) const override;
        size_t children(EntityId entity, EntityId* out, size_t capacity) const override;
        Mat4 worldMatrix(EntityId entity) const override;

        void* findComponent(EntityId entity, ComponentKind kind) override;
        const void* findComponent(EntityId entity, ComponentKind kind) const override;
        bool putComponent(EntityId entity, ComponentKind kind, const void* value) override;
        bool dropComponent(EntityId entity, ComponentKind kind) override;
        Transform& transform(EntityId entity) override;
        const Transform& transform(EntityId entity) const override;
        void setActiveCamera(EntityId entity) override;
        EntityId activeCamera() const override { return activeCamera_; }
        void setEnvironment(EnvironmentHandle environment) override { environment_ = environment; }
        EnvironmentHandle environment() const override { return environment_; }
        void setAmbient(const Color& color) override { ambient_ = color; }
        Color ambient() const override { return ambient_; }
        void setFog(const Fog& fog) override { fog_ = fog; }
        Fog fog() const override { return fog_; }

        bool attach(EntityId entity, Entity* object) override;
        // Attaches an object of a type that came from a scene file or a registered name; `type` is remembered for tools that list entities.
        bool attach(EntityId entity, Entity* object, const std::string& type);
        bool attach(EntityId entity, const char* type) override;
        EntityId spawnType(const char* type, const char* name = "") override;
        Entity* object(EntityId entity) const override;
        const char* typeName(EntityId entity) const override;

        size_t instantiate(ModelHandle model, const Transform& root, const char* name, EntityId* created, size_t capacity) override;
        long long loadFile(const char* path) override;

        using Scene::attach; // keeps the header's template overload visible
        using Scene::find;
        using Scene::children;
        using Scene::forEach;
        using Scene::instantiate;
        using Scene::setParent;

    private:
        // Says in the log that a mesh or a material handle names nothing (see putComponent).
        void warnAboutHandles(EntityId entity, const MeshRenderer& part) const;

        static EntityId toEntity(entt::entity entity) { return EntityId{static_cast<uint32_t>(entt::to_integral(entity))}; }
        static entt::entity toEntt(EntityId entity) { return static_cast<entt::entity>(entity.id); }
        void require(EntityId entity, const char* what) const;

        // The transform of an entity, for the two overloads of transform(): `Self` is SceneImpl or const SceneImpl.
        template<typename Self>
        static auto& transformOf(Self& self, EntityId entity);

        ThreadGuard thread_; // every call comes from the thread that made the scene
        AssetsImpl& assets_;
        EntityTypeRegistry& types_;
        EntityServices services_;
        entt::registry registry_;
        Color ambient_{0.25f, 0.25f, 0.25f};
        Fog fog_;
        EnvironmentHandle environment_;
        EntityId activeCamera_{NullEntityId};
        std::vector<EntityId> pendingDestroy_;
    };

} // Lens::Internal
