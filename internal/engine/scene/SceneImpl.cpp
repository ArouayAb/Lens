#include "engine/scene/SceneImpl.hpp"

#include <stdexcept>
#include <type_traits>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/scene/SceneLoader.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "util/diagnostics/Errors.hpp"
#include "util/files/Text.hpp"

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
            // What is below goes first, each with its own onDestroy. (Copied: destroying a child changes this entity's list, and an onDestroy can destroy more.)
            if (const Hierarchy* below = registry_.try_get<Hierarchy>(toEntt(entity)); below != nullptr && !below->children.empty()) {
                const std::vector<EntityId> children = below->children;
                for (const EntityId child : children) {
                    if (exists(child)) destroy(child);
                }
                require(entity, "destroy"); // a child's onDestroy destroyed this entity
            }
            if (EntityObject* held = registry_.try_get<EntityObject>(toEntt(entity)); held != nullptr && held->object && !held->destroying) {
                held->destroying = true;
                held->object->onDestroy(); // the entity still exists while it runs
                require(entity, "destroy"); // onDestroy destroyed the entity itself
            }
            if (activeCamera_ == entity) activeCamera_ = NullEntityId;
            if (const Hierarchy* above = registry_.try_get<Hierarchy>(toEntt(entity)); above != nullptr && !above->parent.isNull()) {
                std::erase(registry_.get<Hierarchy>(toEntt(above->parent)).children, entity);
            }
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

    // --- Hierarchy --------------------------------------------------------------------------------------------

    Mat4 SceneImpl::worldMatrixOf(entt::entity entity) const
    {
        const Mat4 local = registry_.get<Transform>(entity).matrix();
        const Hierarchy* place = registry_.try_get<Hierarchy>(entity);
        if (place == nullptr || place->parent.isNull()) return local;
        return worldMatrixOf(toEntt(place->parent)) * local;
    }

    Mat4 SceneImpl::worldMatrix(EntityId entity) const
    {
        if (!exists(entity)) return Mat4::identity();
        return worldMatrixOf(toEntt(entity));
    }

    bool SceneImpl::setParent(EntityId child, EntityId parent, bool keepWorld)
    {
        thread_.check("Scene::setParent");
        return guarded(false, [&] {
            require(child, "setParent");
            if (!parent.isNull()) require(parent, "setParent");
            if (child == parent) throw std::invalid_argument("setParent: an entity cannot be its own parent");
            for (EntityId above = parent; !above.isNull(); above = this->parent(above)) {
                if (above == child) throw std::invalid_argument("setParent: the new parent is below the entity, which would make a loop");
            }

            const Mat4 world = worldMatrixOf(toEntt(child));
            Hierarchy& place = registry_.get_or_emplace<Hierarchy>(toEntt(child));
            if (place.parent == parent) return true; // nothing to do (a transform is only rewritten when the parent changes)
            if (!place.parent.isNull()) std::erase(registry_.get<Hierarchy>(toEntt(place.parent)).children, child);
            place.parent = parent;
            if (!parent.isNull()) registry_.get_or_emplace<Hierarchy>(toEntt(parent)).children.push_back(child);

            if (keepWorld) {
                const Mat4 parentWorld = parent.isNull() ? Mat4::identity() : worldMatrixOf(toEntt(parent));
                registry_.get<Transform>(toEntt(child)) = Transform::fromMatrix(parentWorld.inverse() * world);
            }
            return true;
        });
    }

    EntityId SceneImpl::parent(EntityId entity) const
    {
        if (!exists(entity)) return NullEntityId;
        const Hierarchy* place = registry_.try_get<Hierarchy>(toEntt(entity));
        return place != nullptr ? place->parent : NullEntityId;
    }

    size_t SceneImpl::childCount(EntityId entity) const
    {
        if (!exists(entity)) return 0;
        const Hierarchy* place = registry_.try_get<Hierarchy>(toEntt(entity));
        return place != nullptr ? place->children.size() : 0;
    }

    size_t SceneImpl::children(EntityId entity, EntityId* out, size_t capacity) const
    {
        if (!exists(entity)) return 0;
        const Hierarchy* place = registry_.try_get<Hierarchy>(toEntt(entity));
        if (place == nullptr) return 0;
        for (size_t i = 0; i < place->children.size() && i < capacity && out != nullptr; ++i) out[i] = place->children[i];
        return place->children.size();
    }

    // --- Parts ------------------------------------------------------------------------------------------------

    namespace {

        // Calls `function` with the struct that belongs to a kind of part (as std::type_identity<Struct>), and returns what it returns.
        template<typename Result, typename Function>
        Result visitKind(ComponentKind kind, Result unknownKind, Function&& function)
        {
            switch (kind) {
                case ComponentKind::Transform: return function(std::type_identity<Transform>{});
                case ComponentKind::MeshRenderer: return function(std::type_identity<MeshRenderer>{});
                case ComponentKind::Camera: return function(std::type_identity<CameraSettings>{});
                case ComponentKind::DirectionalLight: return function(std::type_identity<DirectionalLight>{});
                case ComponentKind::PointLight: return function(std::type_identity<PointLight>{});
                case ComponentKind::SpotLight: return function(std::type_identity<SpotLight>{});
                case ComponentKind::LightProbeVolume: return function(std::type_identity<LightProbeVolume>{});
                case ComponentKind::Collider: return function(std::type_identity<Collider>{});
                case ComponentKind::RigidBody: return function(std::type_identity<RigidBody>{});
                case ComponentKind::AudioSource: return function(std::type_identity<AudioSource>{});
                case ComponentKind::ParticleEmitter: return function(std::type_identity<ParticleEmitter>{});
            }
            return unknownKind;
        }

    } // namespace

    namespace {

        // The part of a kind, as a pointer to its struct (null if the entity does not exist or does not have one). `Registry` is const or not.
        template<typename Result, typename Registry>
        Result findIn(Registry& registry, EntityId entity, ComponentKind kind)
        {
            const auto handle = static_cast<entt::entity>(entity.id);
            if (entity.isNull() || !registry.valid(handle)) return nullptr;
            return visitKind<Result>(kind, nullptr, [&](auto type) -> Result { return registry.template try_get<typename decltype(type)::type>(handle); });
        }

    } // namespace

    void* SceneImpl::findComponent(EntityId entity, ComponentKind kind) { return findIn<void*>(registry_, entity, kind); }
    const void* SceneImpl::findComponent(EntityId entity, ComponentKind kind) const { return findIn<const void*>(registry_, entity, kind); }

    // A handle that names nothing is not an error the call can return (the renderer skips what it cannot find), so it is said in the log, with the entity: a thing that is silently not drawn is hard to find.
    // An empty material handle is not one: it means the default material.
    void SceneImpl::warnAboutHandles(EntityId entity, const MeshRenderer& part) const
    {
        if (assets_.tryMesh(part.mesh) == nullptr) {
            LENS_LOG(warn, "Scene::setMesh: the entity '{}' was given a mesh handle that names no mesh (it was never made or was released): it will not be drawn", name(entity));
        }
        if (part.material.valid() && assets_.tryMaterial(part.material) == nullptr) {
            LENS_LOG(warn, "Scene::setMesh: the entity '{}' was given a material handle that names no material (it was released): the default material is used", name(entity));
        }
    }

    bool SceneImpl::putComponent(EntityId entity, ComponentKind kind, const void* value)
    {
        thread_.check("Scene::putComponent");
        return guarded(false, [&] {
            require(entity, "putComponent");
            if (value == nullptr) throw std::invalid_argument("putComponent needs a value");
            const bool known = visitKind<bool>(kind, false, [&](auto type) {
                using Part = typename decltype(type)::type;
                registry_.emplace_or_replace<Part>(toEntt(entity), *static_cast<const Part*>(value));
                if constexpr (std::is_same_v<Part, MeshRenderer>) warnAboutHandles(entity, *static_cast<const Part*>(value));
                return true;
            });
            if (!known) throw std::invalid_argument("putComponent: unknown kind of part");
            return true;
        });
    }

    bool SceneImpl::dropComponent(EntityId entity, ComponentKind kind)
    {
        thread_.check("Scene::dropComponent");
        return guarded(false, [&] {
            require(entity, "dropComponent");
            if (kind == ComponentKind::Transform) throw std::invalid_argument("dropComponent: every entity has a Transform");
            if (kind == ComponentKind::Camera && activeCamera_ == entity) activeCamera_ = NullEntityId;
            return visitKind<bool>(kind, false, [&](auto type) { return registry_.remove<typename decltype(type)::type>(toEntt(entity)) > 0; });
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

    void SceneImpl::setActiveCamera(EntityId entity)
    {
        guardedVoid([&] {
            require(entity, "setActiveCamera");
            if (!has<CameraSettings>(entity)) {
                throw std::invalid_argument("setActiveCamera: the entity is not a camera (call setCamera first)");
            }
            activeCamera_ = entity;
        });
    }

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
        return held != nullptr ? held->object.get() : nullptr;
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

    size_t SceneImpl::instantiate(ModelHandle model, const Transform& root, const char* name, EntityId* created, size_t capacity)
    {
        thread_.check("Scene::instantiate");
        return guarded(size_t{0}, [&] {
            const ModelData& data = assets_.model(model);
            size_t count = 0;
            const auto remember = [&](EntityId entity) {
                if (created != nullptr && count < capacity) created[count] = entity;
                ++count;
            };

            const EntityId rootEntity = createEntity(name != nullptr ? name : data.name.c_str());
            transform(rootEntity) = root;
            remember(rootEntity);

            // One entity for each node of the file, under the entity of its parent node (parents come first), with the node's own placement.
            std::vector<EntityId> nodeEntities;
            nodeEntities.reserve(data.nodes.size());
            for (const ModelNodeData& node : data.nodes) {
                const EntityId entity = createEntity(node.name.c_str());
                transform(entity) = Transform::fromMatrix(node.local);
                setParent(entity, node.parent < 0 ? rootEntity : nodeEntities[static_cast<size_t>(node.parent)], false);
                nodeEntities.push_back(entity);
                remember(entity);

                if (node.parts.size() == 1) {
                    const ModelPartData& part = data.parts[node.parts.front()];
                    setMesh(entity, part.mesh, part.material);
                } else if (node.parts.size() > 1) { // each mesh of the node is an entity of its own, in the node's place
                    for (const size_t index : node.parts) {
                        const ModelPartData& part = data.parts[index];
                        const EntityId piece = createEntity(part.name.c_str());
                        setMesh(piece, part.mesh, part.material);
                        setParent(piece, entity, false);
                        remember(piece);
                    }
                }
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
