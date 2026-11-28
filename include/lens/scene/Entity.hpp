#pragma once

#include <lens/input/Actions.hpp>
#include <lens/Api.hpp>
#include <lens/scene/Components.hpp>
#include <lens/Handles.hpp>
#include <lens/input/Input.hpp>
#include <lens/profiling/Profiler.hpp>
#include <type_traits>

namespace Lens {

    class Scene;
    class Assets;
    class Physics;

    // The settings of an entity as written in a scene file: { "type": "Spin", "speed": 90, "axis": [0, 1, 0] }.
    // An entity reads what it needs and falls back to a default for anything missing.
    class Properties {
    public:
        [[nodiscard]] virtual double number(const char* name, double fallback) const = 0;
        [[nodiscard]] virtual Vec3 vec3(const char* name, const Vec3& fallback) const = 0;
        [[nodiscard]] virtual const char* text(const char* name, const char* fallback) const = 0;

    protected:
        ~Properties() = default;
    };

    // What an entity sees of the engine. The engine owns it and keeps it up to date; an Entity only holds a pointer to it.
    struct EntityServices {
        Scene* scene{nullptr};
        Assets* assets{nullptr};
        const Input* input{nullptr};
        const Actions* actions{nullptr};
        Physics* physics{nullptr};
        Profiler* profiler{nullptr};
        double fixedDeltaTime{0.0}; // the length of one fixed step, in seconds
        double deltaTime{0.0}; // seconds since the previous frame
        double time{0.0};      // seconds since the engine started
    };

    // The base class of everything in your game that has behaviour: a player, a coin, a door. Derive from it, override the hooks you need, and
    // the engine does the rest: it creates the object, calls onStart once, then onUpdate every frame, and onDestroy when it is removed.
    //
    //     class Coin : public Lens::Entity {
    //     public:
    //         void onUpdate() override { transform().rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(90.0f * time()), Lens::Vec3::unitY()); }
    //     };
    //     LENS_ENTITY(Coin);                       // that is all: scene files can now say { "type": "Coin" }, and scene.spawn<Coin>() works
    //
    // The object is also an entity of the scene (it has a Transform, can have a mesh, and so on); this class is the behaviour of that entity.
    // Everything else about it (mesh, camera, light) is set on the scene, or in the scene file.
    //
    // The scene owns the object. It is made by your program (`new` in your module) and freed by your program (through release()), never by the
    // library's allocator. The services below work from onStart on, not in the constructor: the object is not in the scene yet.
    class Entity {
    public:
        virtual ~Entity() = default;

        // Called once, on the first frame after the object was attached, before its first onUpdate.
        virtual void onStart() {}
        // Called every frame.
        virtual void onUpdate() {}
        // Called zero, one or more times before onUpdate in a frame, at a fixed interval (fixedDeltaTime(), 1/60 s by default; a setting: EngineSettings::physics.stepsPerSecond): as often
        // as it takes to catch up with the time that has passed, at most a few times a frame. For what has to behave the same at any frame rate. Not called before onStart.
        virtual void onFixedUpdate() {}

        // What touched this entity's collider, once a frame after every entity has run: this entity and `other` both have colliders that are in each other's
        // layers (see Collider), and between them at least one is a trigger (for the Trigger hooks) or none is (for the Collision hooks, which report that the
        // shapes overlap: nothing pushes them apart, except Physics::move for a character). Enter is the first frame they overlap, Stay every frame after, Exit
        // the first frame they do not (also when `other` was destroyed, in which case it no longer exists). Only pairs where at least one of the entities has an
        // object are looked at, so scenery that only has colliders costs nothing here.
        virtual void onTriggerEnter(EntityId /*other*/) {}
        virtual void onTriggerStay(EntityId /*other*/) {}
        virtual void onTriggerExit(EntityId /*other*/) {}
        virtual void onCollisionEnter(EntityId /*other*/) {}
        virtual void onCollisionStay(EntityId /*other*/) {}
        virtual void onCollisionExit(EntityId /*other*/) {}

        // Called when the entity is removed (destroy(), Scene::destroy, Scene::destroyLater). Not called when the whole engine goes away.
        virtual void onDestroy() {}

        // The engine calls this to delete the object. It is defined here, in the header, so it runs inside the module that created the
        // object and memory is freed by the module that allocated it.
        virtual void release() { delete this; }

        // --- What an entity can use ----------------------------------------------------------------------------
        [[nodiscard]] EntityId id() const { return id_; }
        [[nodiscard]] inline const char* name() const;                // defined in Scene.hpp
        [[nodiscard]] inline Transform& transform() const;            // write to it to move, turn or scale the entity (valid until entities are created or destroyed)
        [[nodiscard]] Scene& scene() const { return *services_->scene; }
        [[nodiscard]] Assets& assets() const { return *services_->assets; }
        [[nodiscard]] const Input& input() const { return *services_->input; }
        [[nodiscard]] const Actions& actions() const { return *services_->actions; } // what the player can do (see Actions)
        [[nodiscard]] double deltaTime() const { return services_->deltaTime; } // seconds since the previous frame
        [[nodiscard]] double fixedDeltaTime() const { return services_->fixedDeltaTime; } // seconds in a fixed step (for onFixedUpdate)
        [[nodiscard]] Physics& physics() const { return *services_->physics; } // rays, overlap tests and moving a character (see Physics)
        [[nodiscard]] Profiler& profiler() const { return *services_->profiler; } // times a part of your code: LENS_PROFILE(profiler(), "name")
        [[nodiscard]] double time() const { return services_->time; }           // seconds since the engine started
        // Removes this entity once every entity has run this frame (deleting an entity that is still executing would be a crash).
        inline void destroy() const;                                   // defined in Scene.hpp

        // The engine calls this when it attaches the object to an entity. Not for games.
        void bind(const EntityServices& services, EntityId id)
        {
            services_ = &services;
            id_ = id;
        }

    private:
        const EntityServices* services_{nullptr};
        EntityId id_{};
    };

    // Creates an object of a registered type from the settings of a scene file. See LENS_ENTITY and Engine::registerEntity.
    using EntityFactory = Entity* (*)(const Properties& properties, void* userData);

    // Makes a type known to every engine of this program, by name. LENS_ENTITY calls this before main() starts; call it yourself only for
    // something unusual (a type from a plugin that was loaded later, for example). Registering a name again replaces the type.
    LENS_API bool registerEntityType(const char* name, EntityFactory factory, void* userData);

    namespace detail {

        // A type with a constructor taking the settings gets them; any other type is made with its default constructor.
        template<typename T>
        Entity* makeEntity(const Properties& properties, void*)
        {
            if constexpr (std::is_constructible_v<T, const Properties&>) return new T(properties);
            else return new T();
        }

        // A global object of this type, made by LENS_ENTITY, registers a type while the program starts.
        struct EntityRegistrar {
            EntityRegistrar(const char* name, EntityFactory factory) { registerEntityType(name, factory, nullptr); }
        };

    } // namespace detail

} // Lens

#define LENS_ENTITY_JOIN_(a, b) a##b
#define LENS_ENTITY_NAME_(a, b) LENS_ENTITY_JOIN_(a, b)

// Makes an Entity type known to the engine, by its name, with no further code: write it once, after the class, in a .cpp file (or a header
// that only one .cpp includes). Scene files can then say { "type": "Coin" }, and Scene::spawnType("Coin") works. The type needs a default
// constructor, or one taking `const Lens::Properties&` to read its settings from the scene file.
//
// The registration happens while the program starts. If the class is in a static library, link it so that its object file is kept (CMake:
// target_link_libraries(game PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,mylib>"), or make it an OBJECT library, or list the file in the program).
#define LENS_ENTITY(Type) \
    static const ::Lens::detail::EntityRegistrar LENS_ENTITY_NAME_(lensEntityRegistrar_, __COUNTER__){#Type, &::Lens::detail::makeEntity<Type>}

#include <lens/scene/Scene.hpp>
