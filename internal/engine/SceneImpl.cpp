#include "engine/SceneImpl.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/EntitySystem.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    SceneImpl::SceneImpl(AssetsImpl& assets, EntityTypeRegistry& types) : assets_(assets), types_(types)
    {
        LENS_LOG_BEGIN(info, "SceneImpl::SceneImpl", assets, types);
        services_.scene = this;
        services_.assets = &assets_;
        LENS_LOG_END(info, "SceneImpl::SceneImpl");
    }

    SceneImpl::~SceneImpl()
    {
        LENS_LOG_BEGIN(info, "SceneImpl::~SceneImpl");
        // The registry destroys the EntityObjects, which release their objects through Entity::release(). onDestroy is not called: the whole engine goes away.
        registry_.clear();
        LENS_LOG_END(info, "SceneImpl::~SceneImpl");
    }

    void SceneImpl::require(EntityId entity, const char* what) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::require", entity, what);
        if (entity.isNull() || !registry_.valid(toEntt(entity))) {
            throw std::invalid_argument(std::string(what) + ": the entity does not exist (it was destroyed or never created)");
        }
        LENS_LOG_END(trace, "SceneImpl::require");
    }

    // --- Entities ---------------------------------------------------------------------------------------------

    EntityId SceneImpl::createEntity(const char* name)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::createEntity", name);
        LENS_RETURN(debug, "SceneImpl::createEntity", guarded(NullEntityId, [&] {
            const entt::entity entity = registry_.create();
            registry_.emplace<Name>(entity, Name{name != nullptr ? name : ""});
            registry_.emplace<Transform>(entity);
            return toEntity(entity);
        }));
    }

    void SceneImpl::destroy(EntityId entity)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::destroy", entity);
        guardedVoid([&] {
            require(entity, "destroy");
            if (EntityObject* held = registry_.try_get<EntityObject>(toEntt(entity)); held != nullptr && held->object != nullptr && !held->destroying) {
                held->destroying = true;
                held->object->onDestroy(); // the entity still exists while it runs
                require(entity, "destroy"); // onDestroy destroyed the entity itself
            }
            if (activeCamera_ == entity) activeCamera_ = NullEntityId;
            registry_.destroy(toEntt(entity));
        });
        LENS_LOG_END(debug, "SceneImpl::destroy");
    }

    void SceneImpl::destroyLater(EntityId entity)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::destroyLater", entity);
        pendingDestroy_.push_back(entity);
        LENS_LOG_END(trace, "SceneImpl::destroyLater");
    }

    void SceneImpl::flushDestroyed()
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::flushDestroyed");
        // Destroying an entity can queue more destruction (an entity's onDestroy, for instance): loop until empty.
        while (!pendingDestroy_.empty()) {
            const std::vector<EntityId> batch = std::move(pendingDestroy_);
            pendingDestroy_.clear();
            for (const EntityId entity : batch) {
                if (exists(entity)) destroy(entity);
            }
        }
        LENS_LOG_END(trace, "SceneImpl::flushDestroyed");
    }

    bool SceneImpl::exists(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::exists", entity);
        LENS_RETURN(trace, "SceneImpl::exists", !entity.isNull() && registry_.valid(toEntt(entity)));
    }

    EntityId SceneImpl::find(const char* name) const
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::find", name);
        // The first one in the order the entities were made. (A view visits the newest first, so walk the storage from its start.)
        const std::string wanted = name != nullptr ? name : "";
        const auto* storage = registry_.storage<Name>(); // null while no entity was ever made
        if (storage == nullptr) { LENS_LOG_END(debug, "SceneImpl::find", NullEntityId); return NullEntityId; }
        for (size_t i = 0; i < storage->size(); ++i) {
            const entt::entity entity = *(storage->data() + i);
            if (storage->get(entity).value == wanted) LENS_RETURN(debug, "SceneImpl::find", toEntity(entity));
        }
        { LENS_LOG_END(debug, "SceneImpl::find", NullEntityId); return NullEntityId; }
    }

    const char* SceneImpl::name(EntityId entity) const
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

    Transform& SceneImpl::transform(EntityId entity)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::transform", entity);
        static Transform fallback; // what a bad entity gets, so no exception has to leave the library
        LENS_RETURN(trace, "SceneImpl::transform", *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        }));
    }

    const Transform& SceneImpl::transform(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::transform", entity);
        static const Transform fallback;
        LENS_RETURN(trace, "SceneImpl::transform", *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        }));
    }

    void SceneImpl::setMesh(EntityId entity, MeshHandle mesh, MaterialHandle material)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setMesh", entity, mesh, material);
        guardedVoid([&] {
            require(entity, "setMesh");
            registry_.emplace_or_replace<MeshRenderer>(toEntt(entity), MeshRenderer{mesh, material});
        });
        LENS_LOG_END(debug, "SceneImpl::setMesh");
    }

    bool SceneImpl::hasMesh(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasMesh", entity);
        LENS_RETURN(trace, "SceneImpl::hasMesh", exists(entity) && registry_.all_of<MeshRenderer>(toEntt(entity)));
    }

    MeshRenderer SceneImpl::meshRenderer(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::meshRenderer", entity);
        LENS_RETURN(trace, "SceneImpl::meshRenderer", guarded(MeshRenderer{}, [&] {
            require(entity, "meshRenderer");
            const MeshRenderer* renderer = registry_.try_get<MeshRenderer>(toEntt(entity));
            return renderer != nullptr ? *renderer : MeshRenderer{};
        }));
    }

    void SceneImpl::setCamera(EntityId entity, const CameraSettings& settings)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setCamera", entity, settings);
        guardedVoid([&] {
            require(entity, "setCamera");
            registry_.emplace_or_replace<CameraSettings>(toEntt(entity), settings);
        });
        LENS_LOG_END(debug, "SceneImpl::setCamera");
    }

    bool SceneImpl::hasCamera(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasCamera", entity);
        LENS_RETURN(trace, "SceneImpl::hasCamera", exists(entity) && registry_.all_of<CameraSettings>(toEntt(entity)));
    }

    CameraSettings SceneImpl::camera(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::camera", entity);
        LENS_RETURN(trace, "SceneImpl::camera", guarded(CameraSettings{}, [&] {
            require(entity, "camera");
            const CameraSettings* settings = registry_.try_get<CameraSettings>(toEntt(entity));
            return settings != nullptr ? *settings : CameraSettings{};
        }));
    }

    void SceneImpl::setActiveCamera(EntityId entity)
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

    void SceneImpl::setLight(EntityId entity, const DirectionalLight& light)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setLight", entity, light);
        guardedVoid([&] {
            require(entity, "setLight");
            registry_.emplace_or_replace<DirectionalLight>(toEntt(entity), light);
        });
        LENS_LOG_END(debug, "SceneImpl::setLight");
    }

    bool SceneImpl::hasLight(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasLight", entity);
        LENS_RETURN(trace, "SceneImpl::hasLight", exists(entity) && registry_.all_of<DirectionalLight>(toEntt(entity)));
    }

    DirectionalLight SceneImpl::light(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::light", entity);
        LENS_RETURN(trace, "SceneImpl::light", guarded(DirectionalLight{}, [&] {
            require(entity, "light");
            const DirectionalLight* found = registry_.try_get<DirectionalLight>(toEntt(entity));
            return found != nullptr ? *found : DirectionalLight{};
        }));
    }

    void SceneImpl::setPointLight(EntityId entity, const PointLight& light)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::setPointLight", entity, light);
        guardedVoid([&] {
            require(entity, "setPointLight");
            registry_.emplace_or_replace<PointLight>(toEntt(entity), light);
        });
        LENS_LOG_END(debug, "SceneImpl::setPointLight");
    }

    bool SceneImpl::hasPointLight(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::hasPointLight", entity);
        LENS_RETURN(trace, "SceneImpl::hasPointLight", exists(entity) && registry_.all_of<PointLight>(toEntt(entity)));
    }

    PointLight SceneImpl::pointLight(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::pointLight", entity);
        LENS_RETURN(trace, "SceneImpl::pointLight", guarded(PointLight{}, [&] {
            require(entity, "pointLight");
            const PointLight* found = registry_.try_get<PointLight>(toEntt(entity));
            return found != nullptr ? *found : PointLight{};
        }));
    }

    // --- Behaviour --------------------------------------------------------------------------------------------

    bool SceneImpl::attach(EntityId entity, Entity* object)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::attach", entity, object);
        LENS_RETURN(debug, "SceneImpl::attach", attach(entity, object, std::string{}));
    }

    bool SceneImpl::attach(EntityId entity, Entity* object, const std::string& type)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::attach", entity, object, type);
        if (object == nullptr) {
            setLastError("attach: there is no object");
            LENS_RETURN(debug, "SceneImpl::attach", false);
        }
        if (!exists(entity)) {
            setLastError("attach: the entity does not exist");
            object->release(); // we own it from the moment it was handed over
            LENS_RETURN(debug, "SceneImpl::attach", false);
        }
        if (registry_.all_of<EntityObject>(toEntt(entity))) {
            setLastError("attach: the entity '" + registry_.get<Name>(toEntt(entity)).value + "' already has an object");
            object->release();
            LENS_RETURN(debug, "SceneImpl::attach", false);
        }
        object->bind(services_, entity);
        registry_.emplace<EntityObject>(toEntt(entity), type, object);
        LENS_RETURN(debug, "SceneImpl::attach", true);
    }

    bool SceneImpl::attach(EntityId entity, const char* type)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::attach", entity, type);
        LENS_RETURN(debug, "SceneImpl::attach", guarded(false, [&] {
            require(entity, "attach");
            const std::string typeName = type != nullptr ? type : "";
            const PropertiesImpl defaults;
            Entity* object = types_.create(typeName, defaults); // throws for an unknown name
            return attach(entity, object, typeName);
        }));
    }

    EntityId SceneImpl::spawnType(const char* type, const char* name)
    {
        LENS_LOG_BEGIN(debug, "SceneImpl::spawnType", type, name);
        LENS_RETURN(debug, "SceneImpl::spawnType", guarded(NullEntityId, [&] {
            const std::string typeName = type != nullptr ? type : "";
            const PropertiesImpl defaults;
            Entity* object = types_.create(typeName, defaults); // throws for an unknown name, before anything is created
            const EntityId entity = createEntity(name != nullptr ? name : "");
            attach(entity, object, typeName);
            return entity;
        }));
    }

    Entity* SceneImpl::object(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::object", entity);
        if (!exists(entity)) { LENS_LOG_END(trace, "SceneImpl::object", nullptr); return nullptr; }
        const EntityObject* held = registry_.try_get<EntityObject>(toEntt(entity));
        LENS_RETURN(trace, "SceneImpl::object", held != nullptr ? held->object : nullptr);
    }

    const char* SceneImpl::typeName(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::typeName", entity);
        if (!exists(entity)) { LENS_LOG_END(trace, "SceneImpl::typeName", ""); return ""; }
        const EntityObject* held = registry_.try_get<EntityObject>(toEntt(entity));
        LENS_RETURN(trace, "SceneImpl::typeName", held != nullptr ? held->type.c_str() : "");
    }

    std::vector<EntityId> SceneImpl::entitiesWithObjects() const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::entitiesWithObjects");
        std::vector<EntityId> result;
        for (const auto [entity, held] : registry_.view<const EntityObject>().each()) result.push_back(toEntity(entity));
        { LENS_LOG_END(trace, "SceneImpl::entitiesWithObjects", result); return result; }
    }

    bool SceneImpl::objectNeedsStart(EntityId entity) const
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::objectNeedsStart", entity);
        LENS_RETURN(trace, "SceneImpl::objectNeedsStart", !registry_.get<EntityObject>(toEntt(entity)).started);
    }

    void SceneImpl::markObjectStarted(EntityId entity)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::markObjectStarted", entity);
        registry_.get<EntityObject>(toEntt(entity)).started = true;
        LENS_LOG_END(trace, "SceneImpl::markObjectStarted");
    }

    void SceneImpl::setFrame(const Input& input, double deltaTime, double time)
    {
        LENS_LOG_BEGIN(trace, "SceneImpl::setFrame", input, deltaTime, time);
        services_.input = &input;
        services_.deltaTime = deltaTime;
        services_.time = time;
        LENS_LOG_END(trace, "SceneImpl::setFrame");
    }

    // --- Models and scene files -------------------------------------------------------------------------------

    size_t SceneImpl::instantiate(ModelHandle model, const Transform& root, EntityId* created, size_t capacity)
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
        LENS_RETURN(debug, "SceneImpl::loadFile", guarded(-1LL, [&] { return static_cast<long long>(loadSceneFile(path != nullptr ? path : "", *this, assets_, types_)); }));
    }

} // Lens::Internal
