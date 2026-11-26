#pragma once

#include <cstddef>
#include <lens/Assets.hpp>
#include <lens/Components.hpp>
#include <lens/Handles.hpp>
#include <lens/Entity.hpp>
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
        // Gives the entity the behaviour of type T (see Entity); the arguments go to T's constructor.
        template<typename T, typename... Args>
        EntityRef& attach(Args&&... args);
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

        // --- Parts ------------------------------------------------------------------------------------------
        // Every entity has a Transform. The reference stays valid until entities are created or destroyed.
        [[nodiscard]] virtual Transform& transform(EntityId entity) = 0;
        [[nodiscard]] virtual const Transform& transform(EntityId entity) const = 0;

        virtual void setMesh(EntityId entity, MeshHandle mesh, MaterialHandle material = {}) = 0;
        [[nodiscard]] virtual bool hasMesh(EntityId entity) const = 0;
        [[nodiscard]] virtual MeshRenderer meshRenderer(EntityId entity) const = 0;

        virtual void setCamera(EntityId entity, const CameraSettings& settings) = 0;
        [[nodiscard]] virtual bool hasCamera(EntityId entity) const = 0;
        [[nodiscard]] virtual CameraSettings camera(EntityId entity) const = 0;
        // The camera the renderer looks through. The entity needs camera settings.
        virtual void setActiveCamera(EntityId entity) = 0;
        [[nodiscard]] virtual EntityId activeCamera() const = 0;

        virtual void setLight(EntityId entity, const DirectionalLight& light) = 0;
        [[nodiscard]] virtual bool hasLight(EntityId entity) const = 0;
        [[nodiscard]] virtual DirectionalLight light(EntityId entity) const = 0;

        virtual void setPointLight(EntityId entity, const PointLight& light) = 0;
        [[nodiscard]] virtual bool hasPointLight(EntityId entity) const = 0;
        [[nodiscard]] virtual PointLight pointLight(EntityId entity) const = 0;

        // Light that reaches every surface from everywhere, so nothing is completely black. A linear colour like the lights' (default 0.25).
        virtual void setAmbient(const Color& color) = 0;
        [[nodiscard]] virtual Color ambient() const = 0;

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
        // Creates one entity per part of the model, placed relative to `root`. Returns how many were created and writes
        // the first `capacity` of them to `created` (which may be null when capacity is 0).
        virtual size_t instantiate(ModelHandle model, const Transform& root, EntityId* created, size_t capacity) = 0;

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

        // The same, returning the new entities as a vector. Needs the Assets only to learn how many parts the model has.
        std::vector<EntityId> instantiate(const Assets& assets, ModelHandle model, const Transform& root = {})
        {
            std::vector<EntityId> entities(assets.modelPartCount(model));
            instantiate(model, root, entities.data(), entities.size());
            return entities;
        }

    protected:
        ~Scene() = default; // owned by the Engine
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
    inline EntityRef& EntityRef::setPointLight(const PointLight& light)
    {
        scene_->setPointLight(entity_, light);
        return *this;
    }
    template<typename T, typename... Args>
    EntityRef& EntityRef::attach(Args&&... args)
    {
        scene_->attach<T>(entity_, std::forward<Args>(args)...);
        return *this;
    }
    inline void EntityRef::destroy() { scene_->destroy(entity_); }

} // Lens
