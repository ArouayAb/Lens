#include "engine/SceneImpl.hpp"

#include <stdexcept>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/ScriptSystem.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    SceneImpl::~SceneImpl()
    {
        // The registry destroys the ScriptLists, which destroy the scripts through Script::destroy().
        registry_.clear();
    }

    void SceneImpl::require(Entity entity, const char* what) const
    {
        if (entity.isNull() || !registry_.valid(toEntt(entity))) {
            throw std::invalid_argument(std::string(what) + ": the entity does not exist (it was destroyed or never created)");
        }
    }

    // --- Entities ---------------------------------------------------------------------------------------------

    Entity SceneImpl::createEntity(const char* name)
    {
        return guarded(NullEntity, [&] {
            const entt::entity entity = registry_.create();
            registry_.emplace<Name>(entity, Name{name != nullptr ? name : ""});
            registry_.emplace<Transform>(entity);
            return toEntity(entity);
        });
    }

    void SceneImpl::destroy(Entity entity)
    {
        guardedVoid([&] {
            require(entity, "destroy");
            if (activeCamera_ == entity) activeCamera_ = NullEntity;
            registry_.destroy(toEntt(entity));
        });
    }

    void SceneImpl::destroyLater(Entity entity)
    {
        pendingDestroy_.push_back(entity);
    }

    void SceneImpl::flushDestroyed()
    {
        // Destroying an entity can queue more destruction (a script's destructor, for instance): loop until empty.
        while (!pendingDestroy_.empty()) {
            const std::vector<Entity> batch = std::move(pendingDestroy_);
            pendingDestroy_.clear();
            for (const Entity entity : batch) {
                if (exists(entity)) destroy(entity);
            }
        }
    }

    bool SceneImpl::exists(Entity entity) const
    {
        return !entity.isNull() && registry_.valid(toEntt(entity));
    }

    Entity SceneImpl::find(const char* name) const
    {
        // The first one in the order the entities were made. (A view visits the newest first, so walk the storage from its start.)
        const std::string wanted = name != nullptr ? name : "";
        const auto* storage = registry_.storage<Name>(); // null while no entity was ever made
        if (storage == nullptr) return NullEntity;
        for (size_t i = 0; i < storage->size(); ++i) {
            const entt::entity entity = *(storage->data() + i);
            if (storage->get(entity).value == wanted) return toEntity(entity);
        }
        return NullEntity;
    }

    const char* SceneImpl::name(Entity entity) const
    {
        return guarded("", [&] {
            require(entity, "name");
            return registry_.get<Name>(toEntt(entity)).value.c_str();
        });
    }

    size_t SceneImpl::entityCount() const
    {
        return registry_.view<Name>().size();
    }

    void SceneImpl::forEach(EntityCallback callback, void* userData) const
    {
        for (const auto [entity, name] : registry_.view<const Name>().each()) {
            callback(toEntity(entity), userData);
        }
    }

    // --- Parts ------------------------------------------------------------------------------------------------

    Transform& SceneImpl::transform(Entity entity)
    {
        static Transform fallback; // what a bad entity gets, so no exception has to leave the library
        return *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        });
    }

    const Transform& SceneImpl::transform(Entity entity) const
    {
        static const Transform fallback;
        return *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        });
    }

    void SceneImpl::setMesh(Entity entity, MeshHandle mesh, MaterialHandle material)
    {
        guardedVoid([&] {
            require(entity, "setMesh");
            registry_.emplace_or_replace<MeshRenderer>(toEntt(entity), MeshRenderer{mesh, material});
        });
    }

    bool SceneImpl::hasMesh(Entity entity) const
    {
        return exists(entity) && registry_.all_of<MeshRenderer>(toEntt(entity));
    }

    MeshRenderer SceneImpl::meshRenderer(Entity entity) const
    {
        return guarded(MeshRenderer{}, [&] {
            require(entity, "meshRenderer");
            const MeshRenderer* renderer = registry_.try_get<MeshRenderer>(toEntt(entity));
            return renderer != nullptr ? *renderer : MeshRenderer{};
        });
    }

    void SceneImpl::setCamera(Entity entity, const CameraSettings& settings)
    {
        guardedVoid([&] {
            require(entity, "setCamera");
            registry_.emplace_or_replace<CameraSettings>(toEntt(entity), settings);
        });
    }

    bool SceneImpl::hasCamera(Entity entity) const
    {
        return exists(entity) && registry_.all_of<CameraSettings>(toEntt(entity));
    }

    CameraSettings SceneImpl::camera(Entity entity) const
    {
        return guarded(CameraSettings{}, [&] {
            require(entity, "camera");
            const CameraSettings* settings = registry_.try_get<CameraSettings>(toEntt(entity));
            return settings != nullptr ? *settings : CameraSettings{};
        });
    }

    void SceneImpl::setActiveCamera(Entity entity)
    {
        guardedVoid([&] {
            require(entity, "setActiveCamera");
            if (!registry_.all_of<CameraSettings>(toEntt(entity))) {
                throw std::invalid_argument("setActiveCamera: the entity is not a camera (call setCamera first)");
            }
            activeCamera_ = entity;
        });
    }

    void SceneImpl::setLight(Entity entity, const DirectionalLight& light)
    {
        guardedVoid([&] {
            require(entity, "setLight");
            registry_.emplace_or_replace<DirectionalLight>(toEntt(entity), light);
        });
    }

    bool SceneImpl::hasLight(Entity entity) const
    {
        return exists(entity) && registry_.all_of<DirectionalLight>(toEntt(entity));
    }

    DirectionalLight SceneImpl::light(Entity entity) const
    {
        return guarded(DirectionalLight{}, [&] {
            require(entity, "light");
            const DirectionalLight* found = registry_.try_get<DirectionalLight>(toEntt(entity));
            return found != nullptr ? *found : DirectionalLight{};
        });
    }

    void SceneImpl::setPointLight(Entity entity, const PointLight& light)
    {
        guardedVoid([&] {
            require(entity, "setPointLight");
            registry_.emplace_or_replace<PointLight>(toEntt(entity), light);
        });
    }

    bool SceneImpl::hasPointLight(Entity entity) const
    {
        return exists(entity) && registry_.all_of<PointLight>(toEntt(entity));
    }

    PointLight SceneImpl::pointLight(Entity entity) const
    {
        return guarded(PointLight{}, [&] {
            require(entity, "pointLight");
            const PointLight* found = registry_.try_get<PointLight>(toEntt(entity));
            return found != nullptr ? *found : PointLight{};
        });
    }

    // --- Scripts ----------------------------------------------------------------------------------------------

    void SceneImpl::addScript(Entity entity, Script* script)
    {
        if (script == nullptr) return;
        if (!exists(entity)) {
            setLastError("addScript: the entity does not exist");
            script->destroy(); // we own it from the moment it was handed over
            return;
        }
        guardedVoid([&] {
            ScriptList& list = registry_.get_or_emplace<ScriptList>(toEntt(entity));
            list.entries.push_back({"", script});
        });
    }

    bool SceneImpl::addScript(Entity entity, const char* type)
    {
        return guarded(false, [&] {
            require(entity, "addScript");
            ParamsImpl defaults;
            Script* script = scripts_.create(type != nullptr ? type : "", defaults);
            ScriptList& list = registry_.get_or_emplace<ScriptList>(toEntt(entity));
            list.entries.push_back({type, script});
            return true;
        });
    }

    size_t SceneImpl::scriptCount(Entity entity) const
    {
        if (!exists(entity)) return 0;
        const ScriptList* list = registry_.try_get<ScriptList>(toEntt(entity));
        return list != nullptr ? list->entries.size() : 0;
    }

    const char* SceneImpl::scriptType(Entity entity, size_t index) const
    {
        if (!exists(entity)) return "";
        const ScriptList* list = registry_.try_get<ScriptList>(toEntt(entity));
        return list != nullptr && index < list->entries.size() ? list->entries[index].type.c_str() : "";
    }

    std::vector<Entity> SceneImpl::entitiesWithScripts() const
    {
        std::vector<Entity> result;
        for (const auto [entity, list] : registry_.view<const ScriptList>().each()) result.push_back(toEntity(entity));
        return result;
    }

    bool SceneImpl::scriptNeedsStart(Entity entity, size_t index) const
    {
        return index >= registry_.get<ScriptList>(toEntt(entity)).started;
    }

    void SceneImpl::markScriptStarted(Entity entity, size_t index)
    {
        registry_.get<ScriptList>(toEntt(entity)).started = index + 1;
    }

    Script* SceneImpl::scriptAt(Entity entity, size_t index)
    {
        return registry_.get<ScriptList>(toEntt(entity)).entries[index].script;
    }

    // --- Models and scene files -------------------------------------------------------------------------------

    size_t SceneImpl::instantiate(ModelHandle model, const Transform& root, Entity* created, size_t capacity)
    {
        return guarded(size_t{0}, [&] {
            const ModelData& data = assets_.model(model);
            const Mat4 rootMatrix = root.matrix();

            size_t count = 0;
            for (const ModelPartData& part : data.parts) {
                const entt::entity entity = registry_.create();
                registry_.emplace<Name>(entity, Name{part.name});
                registry_.emplace<Transform>(entity, Transform::fromMatrix(rootMatrix * part.transform));
                registry_.emplace<MeshRenderer>(entity, MeshRenderer{part.mesh, part.material});
                if (created != nullptr && count < capacity) created[count] = toEntity(entity);
                ++count;
            }
            return count;
        });
    }

    long long SceneImpl::loadFile(const char* path)
    {
        return guarded(-1LL, [&] { return static_cast<long long>(loadSceneFile(path != nullptr ? path : "", *this, assets_, scripts_)); });
    }

} // Lens::Internal
