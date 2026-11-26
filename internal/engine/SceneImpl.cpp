#include "engine/SceneImpl.hpp"

#include <stdexcept>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/EntitySystem.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    SceneImpl::SceneImpl(AssetsImpl& assets, EntityTypeRegistry& types) : assets_(assets), types_(types)
    {
        services_.scene = this;
        services_.assets = &assets_;
    }

    SceneImpl::~SceneImpl()
    {
        // The registry destroys the EntityObjects, which release their objects through Entity::release(). onDestroy is not called: the whole engine goes away.
        registry_.clear();
    }

    void SceneImpl::require(EntityId entity, const char* what) const
    {
        if (entity.isNull() || !registry_.valid(toEntt(entity))) {
            throw std::invalid_argument(std::string(what) + ": the entity does not exist (it was destroyed or never created)");
        }
    }

    // --- Entities ---------------------------------------------------------------------------------------------

    EntityId SceneImpl::createEntity(const char* name)
    {
        return guarded(NullEntityId, [&] {
            const entt::entity entity = registry_.create();
            registry_.emplace<Name>(entity, Name{name != nullptr ? name : ""});
            registry_.emplace<Transform>(entity);
            return toEntity(entity);
        });
    }

    void SceneImpl::destroy(EntityId entity)
    {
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
    }

    void SceneImpl::destroyLater(EntityId entity)
    {
        pendingDestroy_.push_back(entity);
    }

    void SceneImpl::flushDestroyed()
    {
        // Destroying an entity can queue more destruction (an entity's onDestroy, for instance): loop until empty.
        while (!pendingDestroy_.empty()) {
            const std::vector<EntityId> batch = std::move(pendingDestroy_);
            pendingDestroy_.clear();
            for (const EntityId entity : batch) {
                if (exists(entity)) destroy(entity);
            }
        }
    }

    bool SceneImpl::exists(EntityId entity) const
    {
        return !entity.isNull() && registry_.valid(toEntt(entity));
    }

    EntityId SceneImpl::find(const char* name) const
    {
        // The first one in the order the entities were made. (A view visits the newest first, so walk the storage from its start.)
        const std::string wanted = name != nullptr ? name : "";
        const auto* storage = registry_.storage<Name>(); // null while no entity was ever made
        if (storage == nullptr) {  return NullEntityId; }
        for (size_t i = 0; i < storage->size(); ++i) {
            const entt::entity entity = *(storage->data() + i);
            if (storage->get(entity).value == wanted) return toEntity(entity);
        }
        return NullEntityId;
    }

    const char* SceneImpl::name(EntityId entity) const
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

    Transform& SceneImpl::transform(EntityId entity)
    {
        static Transform fallback; // what a bad entity gets, so no exception has to leave the library
        return *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        });
    }

    const Transform& SceneImpl::transform(EntityId entity) const
    {
        static const Transform fallback;
        return *guarded(&fallback, [&] {
            require(entity, "transform");
            return &registry_.get<Transform>(toEntt(entity));
        });
    }

    void SceneImpl::setMesh(EntityId entity, MeshHandle mesh, MaterialHandle material)
    {
        guardedVoid([&] {
            require(entity, "setMesh");
            registry_.emplace_or_replace<MeshRenderer>(toEntt(entity), MeshRenderer{mesh, material});
        });
    }

    bool SceneImpl::hasMesh(EntityId entity) const
    {
        return exists(entity) && registry_.all_of<MeshRenderer>(toEntt(entity));
    }

    MeshRenderer SceneImpl::meshRenderer(EntityId entity) const
    {
        return guarded(MeshRenderer{}, [&] {
            require(entity, "meshRenderer");
            const MeshRenderer* renderer = registry_.try_get<MeshRenderer>(toEntt(entity));
            return renderer != nullptr ? *renderer : MeshRenderer{};
        });
    }

    void SceneImpl::setCamera(EntityId entity, const CameraSettings& settings)
    {
        guardedVoid([&] {
            require(entity, "setCamera");
            registry_.emplace_or_replace<CameraSettings>(toEntt(entity), settings);
        });
    }

    bool SceneImpl::hasCamera(EntityId entity) const
    {
        return exists(entity) && registry_.all_of<CameraSettings>(toEntt(entity));
    }

    CameraSettings SceneImpl::camera(EntityId entity) const
    {
        return guarded(CameraSettings{}, [&] {
            require(entity, "camera");
            const CameraSettings* settings = registry_.try_get<CameraSettings>(toEntt(entity));
            return settings != nullptr ? *settings : CameraSettings{};
        });
    }

    void SceneImpl::setActiveCamera(EntityId entity)
    {
        guardedVoid([&] {
            require(entity, "setActiveCamera");
            if (!registry_.all_of<CameraSettings>(toEntt(entity))) {
                throw std::invalid_argument("setActiveCamera: the entity is not a camera (call setCamera first)");
            }
            activeCamera_ = entity;
        });
    }

    void SceneImpl::setLight(EntityId entity, const DirectionalLight& light)
    {
        guardedVoid([&] {
            require(entity, "setLight");
            registry_.emplace_or_replace<DirectionalLight>(toEntt(entity), light);
        });
    }

    bool SceneImpl::hasLight(EntityId entity) const
    {
        return exists(entity) && registry_.all_of<DirectionalLight>(toEntt(entity));
    }

    DirectionalLight SceneImpl::light(EntityId entity) const
    {
        return guarded(DirectionalLight{}, [&] {
            require(entity, "light");
            const DirectionalLight* found = registry_.try_get<DirectionalLight>(toEntt(entity));
            return found != nullptr ? *found : DirectionalLight{};
        });
    }

    void SceneImpl::setPointLight(EntityId entity, const PointLight& light)
    {
        guardedVoid([&] {
            require(entity, "setPointLight");
            registry_.emplace_or_replace<PointLight>(toEntt(entity), light);
        });
    }

    bool SceneImpl::hasPointLight(EntityId entity) const
    {
        return exists(entity) && registry_.all_of<PointLight>(toEntt(entity));
    }

    PointLight SceneImpl::pointLight(EntityId entity) const
    {
        return guarded(PointLight{}, [&] {
            require(entity, "pointLight");
            const PointLight* found = registry_.try_get<PointLight>(toEntt(entity));
            return found != nullptr ? *found : PointLight{};
        });
    }

    // --- Behaviour --------------------------------------------------------------------------------------------

    bool SceneImpl::attach(EntityId entity, Entity* object)
    {
        return attach(entity, object, std::string{});
    }

    bool SceneImpl::attach(EntityId entity, Entity* object, const std::string& type)
    {
        if (object == nullptr) {
            setLastError("attach: there is no object");
            return false;
        }
        if (!exists(entity)) {
            setLastError("attach: the entity does not exist");
            object->release(); // we own it from the moment it was handed over
            return false;
        }
        if (registry_.all_of<EntityObject>(toEntt(entity))) {
            setLastError("attach: the entity '" + registry_.get<Name>(toEntt(entity)).value + "' already has an object");
            object->release();
            return false;
        }
        object->bind(services_, entity);
        registry_.emplace<EntityObject>(toEntt(entity), type, object);
        return true;
    }

    bool SceneImpl::attach(EntityId entity, const char* type)
    {
        return guarded(false, [&] {
            require(entity, "attach");
            const std::string typeName = type != nullptr ? type : "";
            const PropertiesImpl defaults;
            Entity* object = types_.create(typeName, defaults); // throws for an unknown name
            return attach(entity, object, typeName);
        });
    }

    EntityId SceneImpl::spawnType(const char* type, const char* name)
    {
        return guarded(NullEntityId, [&] {
            const std::string typeName = type != nullptr ? type : "";
            const PropertiesImpl defaults;
            Entity* object = types_.create(typeName, defaults); // throws for an unknown name, before anything is created
            const EntityId entity = createEntity(name != nullptr ? name : "");
            attach(entity, object, typeName);
            return entity;
        });
    }

    Entity* SceneImpl::object(EntityId entity) const
    {
        if (!exists(entity)) {  return nullptr; }
        const EntityObject* held = registry_.try_get<EntityObject>(toEntt(entity));
        return held != nullptr ? held->object : nullptr;
    }

    const char* SceneImpl::typeName(EntityId entity) const
    {
        if (!exists(entity)) {  return ""; }
        const EntityObject* held = registry_.try_get<EntityObject>(toEntt(entity));
        return held != nullptr ? held->type.c_str() : "";
    }

    std::vector<EntityId> SceneImpl::entitiesWithObjects() const
    {
        std::vector<EntityId> result;
        for (const auto [entity, held] : registry_.view<const EntityObject>().each()) result.push_back(toEntity(entity));
        return result;
    }

    bool SceneImpl::objectNeedsStart(EntityId entity) const
    {
        return !registry_.get<EntityObject>(toEntt(entity)).started;
    }

    void SceneImpl::markObjectStarted(EntityId entity)
    {
        registry_.get<EntityObject>(toEntt(entity)).started = true;
    }

    void SceneImpl::setFrame(const Input& input, double deltaTime, double time)
    {
        services_.input = &input;
        services_.deltaTime = deltaTime;
        services_.time = time;
    }

    // --- Models and scene files -------------------------------------------------------------------------------

    size_t SceneImpl::instantiate(ModelHandle model, const Transform& root, EntityId* created, size_t capacity)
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
        return guarded(-1LL, [&] { return static_cast<long long>(loadSceneFile(path != nullptr ? path : "", *this, assets_, types_)); });
    }

} // Lens::Internal
