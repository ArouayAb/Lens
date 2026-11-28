#pragma once

#include <cstddef>
#include <lens/assets/Assets.hpp>
#include <lens/scene/Components.hpp>
#include <lens/Handles.hpp>
#include <lens/scene/Entity.hpp>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace Lens {

    class Scene;

    // A small helper that remembers which scene an entity belongs to, so you can write
    // `cube.setMesh(...).attach<Spin>()`. It is just an EntityId plus a pointer; copy it freely.
    class EntityRef {
    public:
        EntityRef(Scene& scene, EntityId entity) : scene_(&scene), entity_(entity) {}

        [[nodiscard]] EntityId entity() const { return entity_; }
        [[nodiscard]] operator EntityId() const { return entity_; } // so it can be passed where an EntityId is expected

        inline Transform& transform() const;
        inline EntityRef& setMesh(MeshHandle mesh, MaterialHandle material = {});
        inline EntityRef& setCamera(const CameraSettings& settings = {});
        inline EntityRef& setLight(const DirectionalLight& light = {});
        inline EntityRef& setPointLight(const PointLight& light = {});
        inline EntityRef& setSpotLight(const SpotLight& light = {});
        inline EntityRef& setLightProbeVolume(const LightProbeVolume& volume = {});
        inline EntityRef& setCollider(const Collider& collider);
        inline EntityRef& setRigidBody(const RigidBody& body);
        inline EntityRef& setAudioSource(const AudioSource& source);
        inline EntityRef& setParticleEmitter(const ParticleEmitter& emitter = {});
        // Gives the entity the behaviour of type T (see Entity); the arguments go to T's constructor.
        template<typename T, typename... Args>
        EntityRef& attach(Args&&... args);
        // Puts the entity under `parent` (see Scene::setParent; by default it keeps its place in the world, with false it keeps its Transform).
        inline EntityRef& setParent(EntityId parent, bool keepWorld = true);
        inline void destroy();

    private:
        Scene* scene_;
        EntityId entity_;
    };

    // All entities of a world. The scene belongs to the Engine (Engine::scene()).
    //
    // An entity has a name, a Transform, and optionally a mesh to draw, camera settings, a light and an object that gives it behaviour (see
    // Entity). There is no way to add your own kinds of parts: keep your game's state in your Entity classes.
    class Scene {
    public:
        // --- Entities -------------------------------------------------------------------------------------
        virtual EntityId createEntity(const char* name) = 0;
        // Destroys the entity and everything below it in the hierarchy (children first).
        virtual void destroy(EntityId entity) = 0;
        // Removes the entity when every entity has run this frame. Use this from an Entity's hooks, including to remove its own
        // entity: deleting an entity that is still executing would be a crash (Entity::destroy does this for you).
        virtual void destroyLater(EntityId entity) = 0;
        [[nodiscard]] virtual bool exists(EntityId entity) const = 0;
        [[nodiscard]] virtual EntityId find(const char* name) const = 0; // the first entity with this name, or NullEntityId
        [[nodiscard]] virtual const char* name(EntityId entity) const = 0;
        [[nodiscard]] virtual size_t entityCount() const = 0;

        // Calls `callback` for every entity. Do not create or destroy entities from inside it.
        using EntityCallback = void (*)(EntityId entity, void* userData);
        virtual void forEach(EntityCallback callback, void* userData) const = 0;

        // --- Hierarchy ------------------------------------------------------------------------------------------
        // An entity can have a parent. Its Transform (scene.transform) is then relative to the parent: where it is, how it is turned and how big it is
        // measured from the parent, so it follows when the parent moves, turns or grows. Without a parent a Transform is relative to the world. What
        // ends up in the world is worldMatrix(entity) = worldMatrix(parent) * the entity's own matrix.
        //
        // Puts `child` under `parent`; a null `parent` takes it out of its hierarchy again (it becomes a root). With `keepWorld` the child's Transform is
        // rewritten so that it stays where it is in the world; without, the Transform is kept as it is and the child jumps to where that means under
        // the new parent. Returns false, and sets Lens::lastError(), if an entity does not exist or the move would make an entity its own ancestor.
        virtual bool setParent(EntityId child, EntityId parent, bool keepWorld) = 0;
        // The parent, or NullEntityId for a root (or an entity that does not exist).
        [[nodiscard]] virtual EntityId parent(EntityId entity) const = 0;
        [[nodiscard]] virtual size_t childCount(EntityId entity) const = 0;
        // Writes the first `capacity` children (in the order they were added) to `out`, and returns how many there are in all.
        virtual size_t children(EntityId entity, EntityId* out, size_t capacity) const = 0;
        // Where the entity is in the world, as a matrix: exact, whatever the scales on the way. (An entity that does not exist gives the identity.)
        [[nodiscard]] virtual Mat4 worldMatrix(EntityId entity) const = 0;

        // --- Parts ------------------------------------------------------------------------------------------
        // An entity has a Transform, and any of the other kinds of parts in ComponentKind (a mesh to draw, camera settings, a light). They are read and
        // written by type: scene.component<MeshRenderer>(entity), scene.set(entity, PointLight{...}), scene.has<CameraSettings>(entity), scene.remove<...>.
        // The functions below are what those use; a new kind of part is a new ComponentKind, not a new function here.
        //
        // The part of that kind, or null if the entity does not have one (or does not exist). The pointer stays valid until entities or parts are created
        // or destroyed.
        [[nodiscard]] virtual void* findComponent(EntityId entity, ComponentKind kind) = 0;
        [[nodiscard]] virtual const void* findComponent(EntityId entity, ComponentKind kind) const = 0;
        // Gives the entity the part (copied from `value`, which points to the struct of that kind), or replaces the one it has. Returns false, and sets
        // Lens::lastError(), if the entity does not exist.
        virtual bool putComponent(EntityId entity, ComponentKind kind, const void* value) = 0;
        // Takes the part away. Returns false if the entity did not have it, or if it is a Transform: every entity has one.
        virtual bool dropComponent(EntityId entity, ComponentKind kind) = 0;

        // Every entity has a Transform. The reference stays valid until entities are created or destroyed.
        [[nodiscard]] virtual Transform& transform(EntityId entity) = 0;
        [[nodiscard]] virtual const Transform& transform(EntityId entity) const = 0;

        template<typename Part>
        [[nodiscard]] Part* component(EntityId entity)
        {
            return static_cast<Part*>(findComponent(entity, ComponentTraits<Part>::kind));
        }
        template<typename Part>
        [[nodiscard]] const Part* component(EntityId entity) const
        {
            return static_cast<const Part*>(findComponent(entity, ComponentTraits<Part>::kind));
        }
        template<typename Part>
        [[nodiscard]] bool has(EntityId entity) const
        {
            return findComponent(entity, ComponentTraits<Part>::kind) != nullptr;
        }
        template<typename Part>
        bool set(EntityId entity, const Part& part)
        {
            static_assert(std::is_trivially_copyable_v<Part>, "a part is copied byte by byte");
            return putComponent(entity, ComponentTraits<Part>::kind, &part);
        }
        template<typename Part>
        bool remove(EntityId entity)
        {
            return dropComponent(entity, ComponentTraits<Part>::kind);
        }

        // The usual parts, by name.
        void setMesh(EntityId entity, MeshHandle mesh, MaterialHandle material = {}) { set(entity, MeshRenderer{mesh, material}); }
        [[nodiscard]] bool hasMesh(EntityId entity) const { return has<MeshRenderer>(entity); }
        [[nodiscard]] MeshRenderer meshRenderer(EntityId entity) const { return valueOf<MeshRenderer>(entity); }

        void setCamera(EntityId entity, const CameraSettings& settings) { set(entity, settings); }
        [[nodiscard]] bool hasCamera(EntityId entity) const { return has<CameraSettings>(entity); }
        [[nodiscard]] CameraSettings camera(EntityId entity) const { return valueOf<CameraSettings>(entity); }
        // The camera the renderer looks through. The entity needs camera settings.
        virtual void setActiveCamera(EntityId entity) = 0;
        [[nodiscard]] virtual EntityId activeCamera() const = 0;

        void setLight(EntityId entity, const DirectionalLight& light) { set(entity, light); }
        [[nodiscard]] bool hasLight(EntityId entity) const { return has<DirectionalLight>(entity); }
        [[nodiscard]] DirectionalLight light(EntityId entity) const { return valueOf<DirectionalLight>(entity); }

        void setPointLight(EntityId entity, const PointLight& light) { set(entity, light); }
        [[nodiscard]] bool hasPointLight(EntityId entity) const { return has<PointLight>(entity); }
        [[nodiscard]] PointLight pointLight(EntityId entity) const { return valueOf<PointLight>(entity); }
        void setSpotLight(EntityId entity, const SpotLight& light) { set(entity, light); }
        [[nodiscard]] bool hasSpotLight(EntityId entity) const { return has<SpotLight>(entity); }
        [[nodiscard]] SpotLight spotLight(EntityId entity) const { return valueOf<SpotLight>(entity); }
        void setLightProbeVolume(EntityId entity, const LightProbeVolume& volume) { set(entity, volume); }
        [[nodiscard]] bool hasLightProbeVolume(EntityId entity) const { return has<LightProbeVolume>(entity); }
        [[nodiscard]] LightProbeVolume lightProbeVolume(EntityId entity) const { return valueOf<LightProbeVolume>(entity); }

        void setCollider(EntityId entity, const Collider& collider) { set(entity, collider); }
        [[nodiscard]] bool hasCollider(EntityId entity) const { return has<Collider>(entity); }
        [[nodiscard]] Collider collider(EntityId entity) const { return valueOf<Collider>(entity); }

        void setRigidBody(EntityId entity, const RigidBody& body) { set(entity, body); }
        [[nodiscard]] bool hasRigidBody(EntityId entity) const { return has<RigidBody>(entity); }
        [[nodiscard]] RigidBody rigidBody(EntityId entity) const { return valueOf<RigidBody>(entity); }

        void setAudioSource(EntityId entity, const AudioSource& source) { set(entity, source); }
        [[nodiscard]] bool hasAudioSource(EntityId entity) const { return has<AudioSource>(entity); }
        [[nodiscard]] AudioSource audioSource(EntityId entity) const { return valueOf<AudioSource>(entity); }
        void setParticleEmitter(EntityId entity, const ParticleEmitter& emitter) { set(entity, emitter); }
        [[nodiscard]] bool hasParticleEmitter(EntityId entity) const { return has<ParticleEmitter>(entity); }
        [[nodiscard]] ParticleEmitter particleEmitter(EntityId entity) const { return valueOf<ParticleEmitter>(entity); }

        // Light that reaches every surface from everywhere, so nothing is completely black. A linear colour like the lights' (default 0.25).
        virtual void setAmbient(const Color& color) = 0;
        [[nodiscard]] virtual Color ambient() const = 0;

        // Fog (see Fog): the default has no density, so no fog.
        virtual void setFog(const Fog& fog) = 0;
        [[nodiscard]] virtual Fog fog() const = 0;

        // The sky around the scene (see Assets::createSkyEnvironment): it lights everything, shiny things reflect it and it is the background. Without
        // one (the default) the scene has only its ambient light and a flat background colour. An invalid handle takes it away again.
        virtual void setEnvironment(EnvironmentHandle environment) = 0;
        [[nodiscard]] virtual EnvironmentHandle environment() const = 0;

        // --- Behaviour: objects of your Entity classes -----------------------------------------------------
        // Gives an entity its behaviour; the scene takes ownership. An entity has at most one object. If it cannot be attached (the entity does not
        // exist, or already has an object) the object is released at once and false is returned; Lens::lastError() says why. See also the templates below.
        virtual bool attach(EntityId entity, Entity* object) = 0;
        // Gives an existing entity a new object of a registered type (see spawnType), with default settings. Returns false, and sets
        // Lens::lastError(), if the name is unknown, the entity does not exist or it already has an object.
        virtual bool attach(EntityId entity, const char* type) = 0;
        // Creates an entity with a new object of a registered type (LENS_ENTITY, or Engine::registerEntity; the built-in ones are "Spin",
        // "Orbit" and "FlyCamera"), with default settings. Returns NullEntityId if the name is unknown.
        virtual EntityId spawnType(const char* type, const char* name = "") = 0;
        // The object of the entity, or null if it has none.
        [[nodiscard]] virtual Entity* object(EntityId entity) const = 0;
        // The registered name of the entity's type, or "" if it has no object or the object was made from code without a name.
        [[nodiscard]] virtual const char* typeName(EntityId entity) const = 0;

        // --- Models and scene files --------------------------------------------------------------------------
        // Places a model: creates a root entity (called `name`, or after the model when `name` is null) with the Transform `root`, and below it one entity
        // for every node of the file, in the hierarchy of the file (a node with several meshes gets one child entity for each). Moving the root moves
        // the whole model. Returns how many entities were created (see Assets::modelEntityCount) and writes the first `capacity` of them to `created`,
        // the root first (`created` may be null when capacity is 0).
        virtual size_t instantiate(ModelHandle model, const Transform& root, const char* name, EntityId* created, size_t capacity) = 0;
        size_t instantiate(ModelHandle model, const Transform& root, EntityId* created, size_t capacity)
        {
            return instantiate(model, root, nullptr, created, capacity);
        }

        // Fills the scene from a JSON scene file (see docs/entities.md). Returns the number of entities created, or -1
        // if something is wrong; Lens::lastError() says what and where.
        virtual long long loadFile(const char* path) = 0;

        // --- Conveniences that live in this header and run in your program --------------------------------------
        EntityRef create(const char* name = "") { return EntityRef(*this, createEntity(name)); }
        EntityRef create(const std::string& name) { return create(name.c_str()); }
        [[nodiscard]] EntityId find(const std::string& name) const { return find(name.c_str()); }

        // Gives an existing entity the behaviour of type T; the arguments go to T's constructor.
        template<typename T, typename... Args>
        T& attach(EntityId entity, Args&&... args)
        {
            static_assert(std::is_base_of_v<Entity, T>, "behaviours must derive from Lens::Entity");
            T* object = new T(std::forward<Args>(args)...); // allocated here, in your module, and freed here by Entity::release
            attach(entity, static_cast<Entity*>(object));
            return *object;
        }

        // Creates an entity with a new T (see Entity); the arguments go to T's constructor.
        template<typename T, typename... Args>
        T& spawn(const char* name = "", Args&&... args)
        {
            return attach<T>(createEntity(name), std::forward<Args>(args)...);
        }

        // The object of the entity as a T, or null if it has none or it is something else.
        template<typename T>
        [[nodiscard]] T* get(EntityId entity) const
        {
            return dynamic_cast<T*>(object(entity));
        }

        // Calls `function(EntityId)` for every entity; lambdas are fine.
        template<typename F>
        void forEach(F&& function) const
        {
            forEach(+[](EntityId entity, void* user) { (*static_cast<std::remove_reference_t<F>*>(user))(entity); }, &function);
        }

        // Where the entity is in the world, split into position, rotation and scale. Exact only without shear (a rotated child of a parent with scales that
        // differ along the axes is sheared; worldMatrix is always exact, and is what is drawn).
        [[nodiscard]] Transform worldTransform(EntityId entity) const { return Transform::fromMatrix(worldMatrix(entity)); }
        bool setParent(EntityId child, EntityId parent) { return setParent(child, parent, true); }
        [[nodiscard]] std::vector<EntityId> children(EntityId entity) const
        {
            std::vector<EntityId> result(childCount(entity));
            children(entity, result.data(), result.size());
            return result;
        }

        // The same, returning the new entities as a vector, the root first. Needs the Assets only to learn how many entities the model makes.
        std::vector<EntityId> instantiate(const Assets& assets, ModelHandle model, const Transform& root = {}, const char* name = nullptr)
        {
            std::vector<EntityId> entities(assets.modelEntityCount(model));
            instantiate(model, root, name, entities.data(), entities.size());
            return entities;
        }

    protected:
        ~Scene() = default; // owned by the Engine

    private:
        // The part of that type, or a default one if there is none.
        template<typename Part>
        [[nodiscard]] Part valueOf(EntityId entity) const
        {
            const Part* found = component<Part>(entity);
            return found != nullptr ? *found : Part{};
        }
    };

    // --- Inline definitions that need the complete Scene ------------------------------------------------------

    inline const char* Entity::name() const { return services_->scene->name(id_); }
    inline Transform& Entity::transform() const { return services_->scene->transform(id_); }
    inline void Entity::destroy() const { services_->scene->destroyLater(id_); }
    inline Transform& EntityRef::transform() const { return scene_->transform(entity_); }

    inline EntityRef& EntityRef::setMesh(MeshHandle mesh, MaterialHandle material)
    {
        scene_->setMesh(entity_, mesh, material);
        return *this;
    }
    inline EntityRef& EntityRef::setCamera(const CameraSettings& settings)
    {
        scene_->setCamera(entity_, settings);
        return *this;
    }
    inline EntityRef& EntityRef::setLight(const DirectionalLight& light)
    {
        scene_->setLight(entity_, light);
        return *this;
    }
    inline EntityRef& EntityRef::setLightProbeVolume(const LightProbeVolume& volume)
    {
        scene_->setLightProbeVolume(entity_, volume);
        return *this;
    }
    inline EntityRef& EntityRef::setSpotLight(const SpotLight& light)
    {
        scene_->setSpotLight(entity_, light);
        return *this;
    }
    inline EntityRef& EntityRef::setPointLight(const PointLight& light)
    {
        scene_->setPointLight(entity_, light);
        return *this;
    }
    inline EntityRef& EntityRef::setCollider(const Collider& collider)
    {
        scene_->setCollider(entity_, collider);
        return *this;
    }
    inline EntityRef& EntityRef::setRigidBody(const RigidBody& body)
    {
        scene_->setRigidBody(entity_, body);
        return *this;
    }
    inline EntityRef& EntityRef::setAudioSource(const AudioSource& source)
    {
        scene_->setAudioSource(entity_, source);
        return *this;
    }
    inline EntityRef& EntityRef::setParticleEmitter(const ParticleEmitter& emitter)
    {
        scene_->setParticleEmitter(entity_, emitter);
        return *this;
    }
    template<typename T, typename... Args>
    EntityRef& EntityRef::attach(Args&&... args)
    {
        scene_->attach<T>(entity_, std::forward<Args>(args)...);
        return *this;
    }
    inline EntityRef& EntityRef::setParent(EntityId parent, bool keepWorld)
    {
        scene_->setParent(entity_, parent, keepWorld);
        return *this;
    }
    inline void EntityRef::destroy() { scene_->destroy(entity_); }

} // Lens
