#pragma once

#include <entt/entt.hpp>
#include <lens/Scene.hpp>
#include <lens/core/Immovable.hpp>
#include <string>
#include <vector>
#include "util/ThreadGuard.hpp"

namespace Lens::Internal {

    class AssetsImpl;
    class EntityTypeRegistry;

    // A name, kept as a part of every entity.
    struct Name {
        std::string value;
    };

    // The object that gives one entity its behaviour (a type derived from Entity). Move-only: the object is unique, and is released through
    // Entity::release(), which runs in the module that made it.
    struct EntityObject {
        std::string type; // the registered name, or "" for an object made from code
        Entity* object{nullptr};
        bool started{false};    // onStart has been called
        bool destroying{false}; // onDestroy has been called

        EntityObject() = default;
        EntityObject(std::string typeName, Entity* instance) : type(std::move(typeName)), object(instance) {}
        EntityObject(const EntityObject&) = delete;
        EntityObject& operator=(const EntityObject&) = delete;
        EntityObject(EntityObject&& other) noexcept :
            type(std::move(other.type)), object(other.object), started(other.started), destroying(other.destroying)
        {
            other.object = nullptr;
        }
        EntityObject& operator=(EntityObject&& other) noexcept
        {
            if (this != &other) {
                release();
                type = std::move(other.type);
                object = other.object;
                started = other.started;
                destroying = other.destroying;
                other.object = nullptr;
            }
            return *this;
        }
        ~EntityObject() { release(); }

        void release() noexcept
        {
            if (object != nullptr) object->release();
            object = nullptr;
        }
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
        [[nodiscard]] std::vector<EntityId> entitiesWithObjects() const;
        [[nodiscard]] bool objectNeedsStart(EntityId entity) const;
        void markObjectStarted(EntityId entity);
        // What the entities' hooks see of the frame (the input, the time).
        void setFrame(const Input& input, double deltaTime, double time);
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

        Transform& transform(EntityId entity) override;
        const Transform& transform(EntityId entity) const override;
        void setMesh(EntityId entity, MeshHandle mesh, MaterialHandle material = {}) override;
        bool hasMesh(EntityId entity) const override;
        MeshRenderer meshRenderer(EntityId entity) const override;
        void setCamera(EntityId entity, const CameraSettings& settings) override;
        bool hasCamera(EntityId entity) const override;
        CameraSettings camera(EntityId entity) const override;
        void setActiveCamera(EntityId entity) override;
        EntityId activeCamera() const override { return activeCamera_; }
        void setLight(EntityId entity, const DirectionalLight& light) override;
        bool hasLight(EntityId entity) const override;
        DirectionalLight light(EntityId entity) const override;
        void setPointLight(EntityId entity, const PointLight& light) override;
        bool hasPointLight(EntityId entity) const override;
        PointLight pointLight(EntityId entity) const override;
        void setEnvironment(EnvironmentHandle environment) override { environment_ = environment; }
        EnvironmentHandle environment() const override { return environment_; }
        void setAmbient(const Color& color) override { ambient_ = color; }
        Color ambient() const override { return ambient_; }

        bool attach(EntityId entity, Entity* object) override;
        // Attaches an object of a type that came from a scene file or a registered name; `type` is remembered for tools that list entities.
        bool attach(EntityId entity, Entity* object, const std::string& type);
        bool attach(EntityId entity, const char* type) override;
        EntityId spawnType(const char* type, const char* name = "") override;
        Entity* object(EntityId entity) const override;
        const char* typeName(EntityId entity) const override;

        size_t instantiate(ModelHandle model, const Transform& root, EntityId* created, size_t capacity) override;
        long long loadFile(const char* path) override;

        using Scene::attach; // keeps the header's template overload visible
        using Scene::find;
        using Scene::forEach;
        using Scene::instantiate;

    private:
        static EntityId toEntity(entt::entity entity) { return EntityId{static_cast<uint32_t>(entt::to_integral(entity))}; }
        static entt::entity toEntt(EntityId entity) { return static_cast<entt::entity>(entity.id); }
        void require(EntityId entity, const char* what) const;

        // The parts an entity can have (mesh, camera, light, point light) are all handled the same way; `what` names the public function, for the error.
        template<typename Part>
        void setPart(EntityId entity, const Part& part, const char* what);
        template<typename Part>
        [[nodiscard]] bool hasPart(EntityId entity) const;
        template<typename Part>
        [[nodiscard]] Part getPart(EntityId entity, const char* what) const; // a part the entity does not have is a default one
        // The transform of an entity, for the two overloads of transform(): `Self` is SceneImpl or const SceneImpl.
        template<typename Self>
        static auto& transformOf(Self& self, EntityId entity);

        ThreadGuard thread_; // every call comes from the thread that made the scene
        AssetsImpl& assets_;
        EntityTypeRegistry& types_;
        EntityServices services_;
        entt::registry registry_;
        Color ambient_{0.25f, 0.25f, 0.25f};
        EnvironmentHandle environment_;
        EntityId activeCamera_{NullEntityId};
        std::vector<EntityId> pendingDestroy_;
    };

} // Lens::Internal
