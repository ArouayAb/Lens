#pragma once

#include <cstddef>
#include <lens/Assets.hpp>
#include <lens/Components.hpp>
#include <lens/Handles.hpp>
#include <lens/Script.hpp>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace Lens {

    class Scene;

    // A small helper that remembers which scene an entity belongs to, so you can write
    // `cube.setMesh(...).addScript<Spin>()`. It is just an Entity plus a pointer; copy it freely.
    class EntityRef {
    public:
        EntityRef(Scene& scene, Entity entity) : scene_(&scene), entity_(entity) {}

        [[nodiscard]] Entity entity() const { return entity_; }
        [[nodiscard]] operator Entity() const { return entity_; } // so it can be passed where an Entity is expected

        inline Transform& transform() const;
        inline EntityRef& setMesh(MeshHandle mesh, MaterialHandle material = {});
        inline EntityRef& setCamera(const CameraSettings& settings = {});
        inline EntityRef& setLight(const DirectionalLight& light = {});
        inline EntityRef& setPointLight(const PointLight& light = {});
        template<typename T, typename... Args>
        EntityRef& addScript(Args&&... args);
        inline void destroy();

    private:
        Scene* scene_;
        Entity entity_;
    };

    // All entities of a world. The scene belongs to the Engine (Engine::scene()).
    //
    // An entity has a name, a Transform, and optionally a mesh to draw, camera settings, a light and scripts.
    // There is no way to add your own kinds of parts: keep your game's state inside your scripts.
    class Scene {
    public:
        // --- Entities -------------------------------------------------------------------------------------
        virtual Entity createEntity(const char* name) = 0;
        virtual void destroy(Entity entity) = 0;
        // Removes the entity when all scripts have run this frame. Use this from a script, including to remove its own
        // entity: deleting an entity whose script is still executing would be a crash.
        virtual void destroyLater(Entity entity) = 0;
        [[nodiscard]] virtual bool exists(Entity entity) const = 0;
        [[nodiscard]] virtual Entity find(const char* name) const = 0; // the first entity with this name, or NullEntity
        [[nodiscard]] virtual const char* name(Entity entity) const = 0;
        [[nodiscard]] virtual size_t entityCount() const = 0;

        // Calls `callback` for every entity. Do not create or destroy entities from inside it.
        using EntityCallback = void (*)(Entity entity, void* userData);
        virtual void forEach(EntityCallback callback, void* userData) const = 0;

        // --- Parts ------------------------------------------------------------------------------------------
        // Every entity has a Transform. The reference stays valid until entities are created or destroyed.
        [[nodiscard]] virtual Transform& transform(Entity entity) = 0;
        [[nodiscard]] virtual const Transform& transform(Entity entity) const = 0;

        virtual void setMesh(Entity entity, MeshHandle mesh, MaterialHandle material = {}) = 0;
        [[nodiscard]] virtual bool hasMesh(Entity entity) const = 0;
        [[nodiscard]] virtual MeshRenderer meshRenderer(Entity entity) const = 0;

        virtual void setCamera(Entity entity, const CameraSettings& settings) = 0;
        [[nodiscard]] virtual bool hasCamera(Entity entity) const = 0;
        [[nodiscard]] virtual CameraSettings camera(Entity entity) const = 0;
        // The camera the renderer looks through. The entity needs camera settings.
        virtual void setActiveCamera(Entity entity) = 0;
        [[nodiscard]] virtual Entity activeCamera() const = 0;

        virtual void setLight(Entity entity, const DirectionalLight& light) = 0;
        [[nodiscard]] virtual bool hasLight(Entity entity) const = 0;
        [[nodiscard]] virtual DirectionalLight light(Entity entity) const = 0;

        virtual void setPointLight(Entity entity, const PointLight& light) = 0;
        [[nodiscard]] virtual bool hasPointLight(Entity entity) const = 0;
        [[nodiscard]] virtual PointLight pointLight(Entity entity) const = 0;

        // Light that reaches every surface from everywhere, so nothing is completely black. A linear colour like the lights' (default 0.25).
        virtual void setAmbient(const Color& color) = 0;
        [[nodiscard]] virtual Color ambient() const = 0;

        // --- Scripts --------------------------------------------------------------------------------------
        // Attaches a script; the scene takes ownership. See also the template below.
        virtual void addScript(Entity entity, Script* script) = 0;
        // Attaches a registered script by name (the built-in ones are "Spin", "Orbit" and "FlyCamera"; add your own with
        // Engine::registerScript). Returns false if the name is unknown.
        virtual bool addScript(Entity entity, const char* type) = 0;
        [[nodiscard]] virtual size_t scriptCount(Entity entity) const = 0;
        [[nodiscard]] virtual const char* scriptType(Entity entity, size_t index) const = 0; // "" for scripts added from code

        // --- Models and scene files --------------------------------------------------------------------------
        // Creates one entity per part of the model, placed relative to `root`. Returns how many were created and writes
        // the first `capacity` of them to `created` (which may be null when capacity is 0).
        virtual size_t instantiate(ModelHandle model, const Transform& root, Entity* created, size_t capacity) = 0;

        // Fills the scene from a JSON scene file (see docs/scripting.md). Returns the number of entities created, or -1
        // if something is wrong; Lens::lastError() says what and where.
        virtual long long loadFile(const char* path) = 0;

        // --- Conveniences that live in this header and run in your program --------------------------------------
        EntityRef create(const char* name = "") { return EntityRef(*this, createEntity(name)); }
        EntityRef create(const std::string& name) { return create(name.c_str()); }
        [[nodiscard]] Entity find(const std::string& name) const { return find(name.c_str()); }

        template<typename T, typename... Args>
        T& addScript(Entity entity, Args&&... args)
        {
            static_assert(std::is_base_of_v<Script, T>, "scripts must derive from Lens::Script");
            T* script = new T(std::forward<Args>(args)...); // allocated here, in your module, and freed here by Script::destroy
            addScript(entity, static_cast<Script*>(script));
            return *script;
        }

        // Calls `function(Entity)` for every entity; lambdas are fine.
        template<typename F>
        void forEach(F&& function) const
        {
            forEach(+[](Entity entity, void* user) { (*static_cast<std::remove_reference_t<F>*>(user))(entity); }, &function);
        }

        // The same, returning the new entities as a vector. Needs the Assets only to learn how many parts the model has.
        std::vector<Entity> instantiate(const Assets& assets, ModelHandle model, const Transform& root = {})
        {
            std::vector<Entity> entities(assets.modelPartCount(model));
            instantiate(model, root, entities.data(), entities.size());
            return entities;
        }

    protected:
        ~Scene() = default; // owned by the Engine
    };

    // --- Inline definitions that need the complete Scene ------------------------------------------------------

    inline Transform& ScriptContext::transform() const { return scene.transform(self); }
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
    EntityRef& EntityRef::addScript(Args&&... args)
    {
        scene_->addScript<T>(entity_, std::forward<Args>(args)...);
        return *this;
    }
    inline void EntityRef::destroy() { scene_->destroy(entity_); }

} // Lens
