#include "engine/SceneImpl.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/ScriptSystem.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    SceneImpl::~SceneImpl()
    {
        LENS_LOG_BEGIN(info, "SceneImpl::~SceneImpl");
        // The registry destroys the ScriptLists, which destroy the scripts through Script::destroy().
        registry_.clear();
        LENS_LOG_END(info, "SceneImpl::~SceneImpl");
    }

    void SceneImpl::require(Entity entity, const char* what) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::require", entity, what);
        if (entity.isNull() || !registry_.valid(toEntt(entity))) {
            throw std::invalid_argument(std::string(what) + ": the entity does not exist (it was destroyed or never created)");
        }
        LENS_LOG_END(trace, "SceneImpl::require");
    }

    // --- Entities ---------------------------------------------------------------------------------------------

    Entity SceneImpl::createEntity(const char* name)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::createEntity", name);
        LENS_RETURN(debug, "SceneImpl::createEntity", guarded(NullEntity, [&] {
            const entt::entity entity = registry_.create();
            registry_.emplace<Name>(entity, Name{name != nullptr ? name : ""});
            registry_.emplace<Transform>(entity);
            return toEntity(entity);
        }));
    }

    void SceneImpl::destroy(Entity entity)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::destroy", entity);
        guardedVoid([&] {
            require(entity, "destroy");
            if (activeCamera_ == entity) activeCamera_ = NullEntity;
            registry_.destroy(toEntt(entity));
        });
        LENS_LOG_END(debug, "SceneImpl::destroy");
    }

    void SceneImpl::destroyLater(Entity entity)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::destroyLater", entity);
        pendingDestroy_.push_back(entity);
        LENS_LOG_END(trace, "SceneImpl::destroyLater");
    }

    void SceneImpl::flushDestroyed()
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::flushDestroyed");
        // Destroying an entity can queue more destruction (a script's destructor, for instance): loop until empty.
        while (!pendingDestroy_.empty()) {
            const std::vector<Entity> batch = std::move(pendingDestroy_);
            pendingDestroy_.clear();
            for (const Entity entity : batch) {
                if (exists(entity)) destroy(entity);
            }
        }
        LENS_LOG_END(trace, "SceneImpl::flushDestroyed");
    }

    bool SceneImpl::exists(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::exists", entity);
        LENS_RETURN(trace, "SceneImpl::exists", !entity.isNull() && registry_.valid(toEntt(entity)));
    }

    Entity SceneImpl::find(const char* name) const
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::find", name);
        // The first one in the order the entities were made. (A view visits the newest first, so walk the storage from its start.)
        const std::string wanted = name != nullptr ? name : "";
        const auto* storage = registry_.storage<Name>(); // null while no entity was ever made
        if (storage == nullptr) { LENS_LOG_END(debug, "SceneImpl::find", NullEntity); return NullEntity; }
        for (size_t i = 0; i < storage->size(); ++i) {
            const entt::entity entity = *(storage->data() + i);
            if (storage->get(entity).value == wanted) LENS_RETURN(debug, "SceneImpl::find", toEntity(entity));
        }
        { LENS_LOG_END(debug, "SceneImpl::find", NullEntity); return NullEntity; }
    }

    const char* SceneImpl::name(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::name", entity);
        LENS_RETURN(trace, "SceneImpl::name", guarded("", [&] {
            require(entity, "name");
            return registry_.get<Name>(toEntt(entity)).value.c_str();
        }));
    }

    size_t SceneImpl::entityCount() const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::entityCount");
        LENS_RETURN(trace, "SceneImpl::entityCount", registry_.view<Name>().size());
    }

    void SceneImpl::forEach(EntityCallback callback, void* userData) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::forEach", callback, userData);
        for (const auto [entity, name] : registry_.view<const Name>().each()) {
            callback(toEntity(entity), userData);
        }
        LENS_LOG_END(trace, "SceneImpl::forEach");
    }

    // --- Parts ------------------------------------------------------------------------------------------------

    Transform& SceneImpl::transform(Entity entity)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::transform", entity);
        static Transform fallback; // what a bad entity gets, so no exception has to leave the library
        LENS_RETURN(trace, "SceneImpl::transform", *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        }));
    }

    const Transform& SceneImpl::transform(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::transform", entity);
        static const Transform fallback;
        LENS_RETURN(trace, "SceneImpl::transform", *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        }));
    }

    void SceneImpl::setMesh(Entity entity, MeshHandle mesh, MaterialHandle material)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setMesh", entity, mesh, material);
        guardedVoid([&] {
            require(entity, "setMesh");
            registry_.emplace_or_replace<MeshRenderer>(toEntt(entity), MeshRenderer{mesh, material});
        });
        LENS_LOG_END(debug, "SceneImpl::setMesh");
    }

    bool SceneImpl::hasMesh(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasMesh", entity);
        LENS_RETURN(trace, "SceneImpl::hasMesh", exists(entity) && registry_.all_of<MeshRenderer>(toEntt(entity)));
    }

    MeshRenderer SceneImpl::meshRenderer(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::meshRenderer", entity);
        LENS_RETURN(trace, "SceneImpl::meshRenderer", guarded(MeshRenderer{}, [&] {
            require(entity, "meshRenderer");
            const MeshRenderer* renderer = registry_.try_get<MeshRenderer>(toEntt(entity));
            return renderer != nullptr ? *renderer : MeshRenderer{};
        }));
    }

    void SceneImpl::setCamera(Entity entity, const CameraSettings& settings)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setCamera", entity, settings);
        guardedVoid([&] {
            require(entity, "setCamera");
            registry_.emplace_or_replace<CameraSettings>(toEntt(entity), settings);
        });
        LENS_LOG_END(debug, "SceneImpl::setCamera");
    }

    bool SceneImpl::hasCamera(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasCamera", entity);
        LENS_RETURN(trace, "SceneImpl::hasCamera", exists(entity) && registry_.all_of<CameraSettings>(toEntt(entity)));
    }

    CameraSettings SceneImpl::camera(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::camera", entity);
        LENS_RETURN(trace, "SceneImpl::camera", guarded(CameraSettings{}, [&] {
            require(entity, "camera");
            const CameraSettings* settings = registry_.try_get<CameraSettings>(toEntt(entity));
            return settings != nullptr ? *settings : CameraSettings{};
        }));
    }

    void SceneImpl::setActiveCamera(Entity entity)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setActiveCamera", entity);
        guardedVoid([&] {
            require(entity, "setActiveCamera");
            if (!registry_.all_of<CameraSettings>(toEntt(entity))) {
                throw std::invalid_argument("setActiveCamera: the entity is not a camera (call setCamera first)");
            }
            activeCamera_ = entity;
        });
        LENS_LOG_END(debug, "SceneImpl::setActiveCamera");
    }

    void SceneImpl::setLight(Entity entity, const DirectionalLight& light)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setLight", entity, light);
        guardedVoid([&] {
            require(entity, "setLight");
            registry_.emplace_or_replace<DirectionalLight>(toEntt(entity), light);
        });
        LENS_LOG_END(debug, "SceneImpl::setLight");
    }

    bool SceneImpl::hasLight(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasLight", entity);
        LENS_RETURN(trace, "SceneImpl::hasLight", exists(entity) && registry_.all_of<DirectionalLight>(toEntt(entity)));
    }

    DirectionalLight SceneImpl::light(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::light", entity);
        LENS_RETURN(trace, "SceneImpl::light", guarded(DirectionalLight{}, [&] {
            require(entity, "light");
            const DirectionalLight* found = registry_.try_get<DirectionalLight>(toEntt(entity));
            return found != nullptr ? *found : DirectionalLight{};
        }));
    }

    void SceneImpl::setPointLight(Entity entity, const PointLight& light)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setPointLight", entity, light);
        guardedVoid([&] {
            require(entity, "setPointLight");
            registry_.emplace_or_replace<PointLight>(toEntt(entity), light);
        });
        LENS_LOG_END(debug, "SceneImpl::setPointLight");
    }

    bool SceneImpl::hasPointLight(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasPointLight", entity);
        LENS_RETURN(trace, "SceneImpl::hasPointLight", exists(entity) && registry_.all_of<PointLight>(toEntt(entity)));
    }

    PointLight SceneImpl::pointLight(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::pointLight", entity);
        LENS_RETURN(trace, "SceneImpl::pointLight", guarded(PointLight{}, [&] {
            require(entity, "pointLight");
            const PointLight* found = registry_.try_get<PointLight>(toEntt(entity));
            return found != nullptr ? *found : PointLight{};
        }));
    }

    // --- Scripts ----------------------------------------------------------------------------------------------

    void SceneImpl::addScript(Entity entity, Script* script)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::addScript", entity, script);
        if (script == nullptr) LENS_RETURN_VOID(debug, "SceneImpl::addScript");
        if (!exists(entity)) {
            setLastError("addScript: the entity does not exist");
            script->destroy(); // we own it from the moment it was handed over
            LENS_RETURN_VOID(debug, "SceneImpl::addScript");
        }
        guardedVoid([&] {
            ScriptList& list = registry_.get_or_emplace<ScriptList>(toEntt(entity));
            list.entries.push_back({"", script});
        });
        LENS_LOG_END(debug, "SceneImpl::addScript");
    }

    bool SceneImpl::addScript(Entity entity, const char* type)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::addScript", entity, type);
        LENS_RETURN(debug, "SceneImpl::addScript", guarded(false, [&] {
            require(entity, "addScript");
            ParamsImpl defaults;
            Script* script = scripts_.create(type != nullptr ? type : "", defaults);
            ScriptList& list = registry_.get_or_emplace<ScriptList>(toEntt(entity));
            list.entries.push_back({type, script});
            return true;
        }));
    }

    size_t SceneImpl::scriptCount(Entity entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::scriptCount", entity);
        if (!exists(entity)) { LENS_LOG_END(trace, "SceneImpl::scriptCount", 0); return 0; }
        const ScriptList* list = registry_.try_get<ScriptList>(toEntt(entity));
        LENS_RETURN(trace, "SceneImpl::scriptCount", list != nullptr ? list->entries.size() : 0);
    }

    const char* SceneImpl::scriptType(Entity entity, size_t index) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::scriptType", entity, index);
        if (!exists(entity)) { LENS_LOG_END(trace, "SceneImpl::scriptType", ""); return ""; }
        const ScriptList* list = registry_.try_get<ScriptList>(toEntt(entity));
        LENS_RETURN(trace, "SceneImpl::scriptType", list != nullptr && index < list->entries.size() ? list->entries[index].type.c_str() : "");
    }

    std::vector<Entity> SceneImpl::entitiesWithScripts() const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::entitiesWithScripts");
        std::vector<Entity> result;
        for (const auto [entity, list] : registry_.view<const ScriptList>().each()) result.push_back(toEntity(entity));
        { LENS_LOG_END(trace, "SceneImpl::entitiesWithScripts", result); return result; }
    }

    bool SceneImpl::scriptNeedsStart(Entity entity, size_t index) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::scriptNeedsStart", entity, index);
        LENS_RETURN(trace, "SceneImpl::scriptNeedsStart", index >= registry_.get<ScriptList>(toEntt(entity)).started);
    }

    void SceneImpl::markScriptStarted(Entity entity, size_t index)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::markScriptStarted", entity, index);
        registry_.get<ScriptList>(toEntt(entity)).started = index + 1;
        LENS_LOG_END(trace, "SceneImpl::markScriptStarted");
    }

    Script* SceneImpl::scriptAt(Entity entity, size_t index)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::scriptAt", entity, index);
        LENS_RETURN(trace, "SceneImpl::scriptAt", registry_.get<ScriptList>(toEntt(entity)).entries[index].script);
    }

    // --- Models and scene files -------------------------------------------------------------------------------

    size_t SceneImpl::instantiate(ModelHandle model, const Transform& root, Entity* created, size_t capacity)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::instantiate", model, root, created, capacity);
        LENS_RETURN(debug, "SceneImpl::instantiate", guarded(size_t{0}, [&] {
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
        }));
    }

    long long SceneImpl::loadFile(const char* path)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::loadFile", path);
        LENS_RETURN(debug, "SceneImpl::loadFile", guarded(-1LL, [&] { return static_cast<long long>(loadSceneFile(path != nullptr ? path : "", *this, assets_, scripts_)); }));
    }

} // Lens::Internal
