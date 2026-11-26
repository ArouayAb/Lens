#include "engine/SceneImpl.hpp"

#include <stdexcept>
#include <type_traits>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/EntitySystem.hpp"
#include "util/Errors.hpp"
#include "util/Text.hpp"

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
        thread_.check("Scene::createEntity");
        return guarded(NullEntityId, [&] {
            const entt::entity entity = registry_.create();
            registry_.emplace<Name>(entity, Name{textOf(name)});
            registry_.emplace<Transform>(entity);
            return toEntity(entity);
        });
    }

    void SceneImpl::destroy(EntityId entity)
    {
        thread_.check("Scene::destroy");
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
        thread_.check("Scene::destroyLater");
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
        const std::string wanted = textOf(name);
        const auto* storage = registry_.storage<Name>(); // null while no entity was ever made
        if (storage == nullptr) { return NullEntityId; }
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

    template<typename Part>
    void SceneImpl::setPart(EntityId entity, const Part& part, const char* what)
    {
        guardedVoid([&] {
            require(entity, what);
            registry_.emplace_or_replace<Part>(toEntt(entity), part);
        });
    }

    template<typename Part>
    bool SceneImpl::hasPart(EntityId entity) const
    {
        return exists(entity) && registry_.all_of<Part>(toEntt(entity));
    }

    template<typename Part>
    Part SceneImpl::getPart(EntityId entity, const char* what) const
    {
        return guarded(Part{}, [&] {
            require(entity, what);
            const Part* found = registry_.try_get<Part>(toEntt(entity));
            return found != nullptr ? *found : Part{};
        });
    }

    template<typename Self>
    auto& SceneImpl::transformOf(Self& self, EntityId entity)
    {
        using Result = std::conditional_t<std::is_const_v<Self>, const Transform, Transform>;
        static Result fallback; // what a bad entity gets, so no exception has to leave the library
        return *guarded(&fallback, [&]() -> Result* {
            self.require(entity, "transform");
            return &self.registry_.template get<Transform>(toEntt(entity));
        });
    }

    Transform& SceneImpl::transform(EntityId entity) { return transformOf(*this, entity); }
    const Transform& SceneImpl::transform(EntityId entity) const { return transformOf(*this, entity); }

    void SceneImpl::setMesh(EntityId entity, MeshHandle mesh, MaterialHandle material) { setPart(entity, MeshRenderer{mesh, material}, "setMesh"); }
    bool SceneImpl::hasMesh(EntityId entity) const { return hasPart<MeshRenderer>(entity); }
    MeshRenderer SceneImpl::meshRenderer(EntityId entity) const { return getPart<MeshRenderer>(entity, "meshRenderer"); }

    void SceneImpl::setCamera(EntityId entity, const CameraSettings& settings) { setPart(entity, settings, "setCamera"); }
    bool SceneImpl::hasCamera(EntityId entity) const { return hasPart<CameraSettings>(entity); }
    CameraSettings SceneImpl::camera(EntityId entity) const { return getPart<CameraSettings>(entity, "camera"); }

    void SceneImpl::setActiveCamera(EntityId entity)
    {
        guardedVoid([&] {
            require(entity, "setActiveCamera");
            if (!hasPart<CameraSettings>(entity)) {
                throw std::invalid_argument("setActiveCamera: the entity is not a camera (call setCamera first)");
            }
            activeCamera_ = entity;
        });
    }

    void SceneImpl::setLight(EntityId entity, const DirectionalLight& light) { setPart(entity, light, "setLight"); }
    bool SceneImpl::hasLight(EntityId entity) const { return hasPart<DirectionalLight>(entity); }
    DirectionalLight SceneImpl::light(EntityId entity) const { return getPart<DirectionalLight>(entity, "light"); }

    void SceneImpl::setPointLight(EntityId entity, const PointLight& light) { setPart(entity, light, "setPointLight"); }
    bool SceneImpl::hasPointLight(EntityId entity) const { return hasPart<PointLight>(entity); }
    PointLight SceneImpl::pointLight(EntityId entity) const { return getPart<PointLight>(entity, "pointLight"); }

    // --- Behaviour --------------------------------------------------------------------------------------------

    bool SceneImpl::attach(EntityId entity, Entity* object)
    {
        thread_.check("Scene::attach");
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
        thread_.check("Scene::attach");
        return guarded(false, [&] {
            require(entity, "attach");
            const std::string typeName = textOf(type);
            const PropertiesImpl defaults;
            Entity* object = types_.create(typeName, defaults); // throws for an unknown name
            return attach(entity, object, typeName);
        });
    }

    EntityId SceneImpl::spawnType(const char* type, const char* name)
    {
        thread_.check("Scene::spawnType");
        return guarded(NullEntityId, [&] {
            const std::string typeName = textOf(type);
            const PropertiesImpl defaults;
            Entity* object = types_.create(typeName, defaults); // throws for an unknown name, before anything is created
            const EntityId entity = createEntity(name != nullptr ? name : "");
            attach(entity, object, typeName);
            return entity;
        });
    }

    Entity* SceneImpl::object(EntityId entity) const
    {
        if (!exists(entity)) { return nullptr; }
        const EntityObject* held = registry_.try_get<EntityObject>(toEntt(entity));
        return held != nullptr ? held->object : nullptr;
    }

    const char* SceneImpl::typeName(EntityId entity) const
    {
        if (!exists(entity)) { return ""; }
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
        thread_.check("Scene::instantiate");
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
        thread_.check("Scene::loadFile");
        return guarded(-1LL, [&] { return static_cast<long long>(loadSceneFile(textOf(path), *this, assets_, types_)); });
    }

} // Lens::Internal
