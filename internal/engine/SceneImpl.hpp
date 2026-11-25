#pragma once

#include <entt/entt.hpp>
#include "util/Log.hpp"
#include <lens/Scene.hpp>
#include <lens/core/Immovable.hpp>
#include <string>
#include <vector>

namespace Lens::Internal {

    class AssetsImpl;
    class ScriptRegistryImpl;

    // A name, kept as a part of every entity.
    struct Name {
        std::string value;
    };

    // The scripts of one entity. Move-only: the scripts are unique, and are destroyed through Script::destroy().
    struct ScriptList {
        struct Entry {
            std::string type; // the registered name, or "" for scripts added from code
            Script* script;
        };

        ScriptList() = default;
        ScriptList(const ScriptList&) = delete;
        ScriptList& operator=(const ScriptList&) = delete;
        ScriptList(ScriptList&& other) noexcept : entries(std::move(other.entries)), started(other.started) { other.entries.clear(); }
        ScriptList& operator=(ScriptList&& other) noexcept
        {
            if (this != &other) {
                destroyAll();
                entries = std::move(other.entries);
                started = other.started;
                other.entries.clear();
            }
            return *this;
        }
        ~ScriptList() { destroyAll(); }

        void destroyAll() noexcept
        {
            LENS_LOG_BEGIN(debug, "ScriptList::destroyAll");
            for (Entry& entry : entries) entry.script->destroy();
            entries.clear();
            LENS_LOG_END(debug, "ScriptList::destroyAll");
        }

        std::vector<Entry> entries;
        size_t started{0}; // the first `started` entries have had onStart called
    };

    // The Scene interface on top of EnTT. EnTT is only known in here: the rest of Lens sees the Scene interface,
    // your program sees it too.
    class SceneImpl final : public Scene, Immovable {
    public:
        SceneImpl(AssetsImpl& assets, ScriptRegistryImpl& scripts) : assets_(assets), scripts_(scripts) {}
        ~SceneImpl();

        // --- engine-internal ---------------------------------------------------------------------------------
        [[nodiscard]] entt::registry& registry() noexcept { return registry_; }
        [[nodiscard]] const entt::registry& registry() const noexcept { return registry_; }
        [[nodiscard]] std::vector<Entity> entitiesWithScripts() const;
        [[nodiscard]] bool scriptNeedsStart(Entity entity, size_t index) const;
        void markScriptStarted(Entity entity, size_t index);
        [[nodiscard]] Script* scriptAt(Entity entity, size_t index);
        void flushDestroyed(); // applies destroyLater()

        // --- Scene interface ---------------------------------------------------------------------------------
        Entity createEntity(const char* name) override;
        void destroy(Entity entity) override;
        void destroyLater(Entity entity) override;
        bool exists(Entity entity) const override;
        Entity find(const char* name) const override;
        const char* name(Entity entity) const override;
        size_t entityCount() const override;
        void forEach(EntityCallback callback, void* userData) const override;

        Transform& transform(Entity entity) override;
        const Transform& transform(Entity entity) const override;
        void setMesh(Entity entity, MeshHandle mesh, MaterialHandle material = {}) override;
        bool hasMesh(Entity entity) const override;
        MeshRenderer meshRenderer(Entity entity) const override;
        void setCamera(Entity entity, const CameraSettings& settings) override;
        bool hasCamera(Entity entity) const override;
        CameraSettings camera(Entity entity) const override;
        void setActiveCamera(Entity entity) override;
        Entity activeCamera() const override { return activeCamera_; }
        void setLight(Entity entity, const DirectionalLight& light) override;
        bool hasLight(Entity entity) const override;
        DirectionalLight light(Entity entity) const override;
        void setPointLight(Entity entity, const PointLight& light) override;
        bool hasPointLight(Entity entity) const override;
        PointLight pointLight(Entity entity) const override;
        void setAmbient(const Color& color) override { ambient_ = color; }
        Color ambient() const override { return ambient_; }

        void addScript(Entity entity, Script* script) override;
        bool addScript(Entity entity, const char* type) override;
        size_t scriptCount(Entity entity) const override;
        const char* scriptType(Entity entity, size_t index) const override;

        size_t instantiate(ModelHandle model, const Transform& root, Entity* created, size_t capacity) override;
        long long loadFile(const char* path) override;

        using Scene::addScript; // keeps the header's template overload visible
        using Scene::find;
        using Scene::forEach;
        using Scene::instantiate;

    private:
        static Entity toEntity(entt::entity entity) { return Entity{static_cast<uint32_t>(entt::to_integral(entity))}; }
        static entt::entity toEntt(Entity entity) { return static_cast<entt::entity>(entity.id); }
        void require(Entity entity, const char* what) const;

        AssetsImpl& assets_;
        ScriptRegistryImpl& scripts_;
        entt::registry registry_;
        Color ambient_{0.25f, 0.25f, 0.25f};
        Entity activeCamera_{NullEntity};
        std::vector<Entity> pendingDestroy_;
    };

} // Lens::Internal
