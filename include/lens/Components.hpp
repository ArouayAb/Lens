#pragma once

#include <cstdint>
#include <lens/Audio.hpp>
#include <lens/Handles.hpp>
#include <lens/core/Color.hpp>
#include <lens/core/Math.hpp>

// The parts an entity can have. They are plain data; the Scene stores them, the renderer and your Entity classes use them.

namespace Lens {

    // Where an entity is, how it is turned and how big it is, relative to the world. Every entity has one.
    struct Transform {
        Vec3 position{0.0f, 0.0f, 0.0f};
        Quat rotation{}; // no rotation
        Vec3 scale{1.0f, 1.0f, 1.0f};

        // Local space -> world space.
        [[nodiscard]] Mat4 matrix() const
        {
            // Scale first, then rotate, then move: translation * rotation * scaling, the rightmost applying first. Written out, because the three matrices multiplied are mostly zeros
            // and ones (two full 4x4 products for what is the rotation's columns scaled, and the position as the last column): the same numbers for a quarter of the work, which counts
            // when the renderer asks for the matrix of every entity.
            const Mat4 turned = Mat4::rotation(rotation);
            return {turned.columns[0] * scale.x, turned.columns[1] * scale.y, turned.columns[2] * scale.z, Vec4{position.x, position.y, position.z, 1.0f}};
        }

        // The directions the entity faces. A camera looks along its forward direction (-Z).
        [[nodiscard]] Vec3 forward() const { return rotation * Vec3{0.0f, 0.0f, -1.0f}; }
        [[nodiscard]] Vec3 right() const { return rotation * Vec3{1.0f, 0.0f, 0.0f}; }
        [[nodiscard]] Vec3 up() const { return rotation * Vec3{0.0f, 1.0f, 0.0f}; }

        // Splits a matrix back into position, rotation and scale (assumes no shear and positive scale).
        [[nodiscard]] static Transform fromMatrix(const Mat4& matrix)
        {
            const Vec3 xAxis = matrix[0].xyz();
            const Vec3 yAxis = matrix[1].xyz();
            const Vec3 zAxis = matrix[2].xyz();

            Transform transform;
            transform.position = matrix[3].xyz();
            transform.scale = {length(xAxis), length(yAxis), length(zAxis)};
            transform.rotation = Quat::fromAxes(xAxis / transform.scale.x, yAxis / transform.scale.y, zAxis / transform.scale.z);
            return transform;
        }
    };

    // Draw this entity: a mesh with a material. An invalid material means "the default material".
    struct MeshRenderer {
        MeshHandle mesh;
        MaterialHandle material;
    };

    // Makes an entity a camera. Its Transform says where it is and where it looks.
    struct CameraSettings {
        Angle fovY{Angle::degrees(50.0f)}; // the full vertical opening angle
        float nearPlane{0.1f};
        float farPlane{100.0f};
    };

    // A light that shines in one direction everywhere (like the sun).
    // Light that comes from one direction everywhere, like the sun. Only the direction matters; the entity's position does not.
    // Colours of lights are linear light values (not sRGB): white is (1, 1, 1), and the light's strength is colour times intensity.
    // The scene uses the first directional light it finds.
    struct DirectionalLight {
        Vec3 direction{-0.5f, -1.0f, -0.3f}; // direction the light travels
        Color color{1.0f, 1.0f, 1.0f};
        float intensity{0.75f};              // the default, with the default ambient light, lights a surface facing the light fully
    };

    // A light that shines in all directions from the entity's position and fades to nothing at `radius`.
    // The scene draws up to 128 of them at a time (the ones closest to the camera); each part of the picture checks only the lights that reach it.
    struct PointLight {
        Color color{1.0f, 1.0f, 1.0f};
        float intensity{4.0f};
        float radius{8.0f};                  // world units; the light has no effect further away
    };

    enum class ColliderShape : uint8_t { Box, Sphere, Capsule };

    // Gives an entity a shape that things can touch: for rays, for overlap tests, for events when things touch, and for a character that is moved and
    // must not walk through walls (see Physics). It is not drawn, and it has no mass: nothing falls or is pushed (that is rigid bodies, which come later).
    //
    // The shape is in the entity's own space, moved by `offset`, and goes where the entity goes: the entity's world place and scale are the shape's (see
    // Scene::worldMatrix), so a collider on a child follows its parent. A box takes all of the entity's scale; a sphere and a capsule take the largest, so they
    // stay round.
    //   Box:     `size` is half of the width, height and depth: the default is the unit cube, the size of the engine's cube mesh.
    //   Sphere:  `size.x` is the radius.
    //   Capsule: `size.x` is the radius and `size.y` is half the length of the straight part between the two round ends; it stands along the entity's own Y.
    struct Collider {
        ColliderShape shape{ColliderShape::Box};
        Vec3 size{0.5f, 0.5f, 0.5f};
        Vec3 offset{0.0f, 0.0f, 0.0f}; // where the middle of the shape is, in the entity's own space
        // A trigger is passed through: it blocks nothing and rays do not hit it, but it is found by overlap tests and tells the entities that touch it
        // (Entity::onTriggerEnter). A coin, a door's zone, the area of an explosion.
        bool trigger{false};
        // Which group this collider is in, and which groups it looks at, as bits (1 is the first group, 2 the second, 4 the third, ...). Two colliders only
        // take notice of each other when each is in a group the other looks at; a query only finds the groups its own mask has.
        uint32_t layer{1};
        uint32_t mask{0xFFFFFFFFu};

        friend constexpr bool operator==(const Collider&, const Collider&) = default;
    };

    enum class BodyType : uint8_t { Static, Dynamic, Kinematic };

    // Makes an entity a rigid body: the engine simulates it. A body needs a Collider on the same entity, which is its shape (a box, a sphere or a capsule: see
    // Collider); the body's size and place come from the entity (its world place and scale, when the body is made). See Physics for pushing it, and docs/physics.md.
    //   Static:    never moves: floors, walls, scenery. Other bodies hit it.
    //   Dynamic:   moved by the simulation: gravity pulls it down, things push it, it bounces, slides and comes to rest. The simulation writes its place to the
    //              entity's Transform every frame. To put it somewhere (a respawn), set the Transform. A dynamic body cannot have a parent.
    //   Kinematic: moved by your code (its Transform, or Physics::move), and pushes dynamic bodies out of its way as it goes. A moving platform, a character.
    // The values are read when the body is made, and the body is made again (it starts with no speed) when any of them, or the collider or the scale, changes.
    struct RigidBody {
        BodyType type{BodyType::Dynamic};
        float mass{1.0f};          // in kilograms, for a dynamic body (more than 0)
        float friction{0.5f};      // 0 slides forever, 1 grips: between this body and what it touches the two are combined
        float restitution{0.0f};   // bounciness, 0 (stays down) to 1 (comes back as fast as it fell)
        float linearDamping{0.05f};   // how much of its speed it loses each second without anything touching it, as a share (0 none, 1 stops at once)
        float angularDamping{0.05f};  // the same for its spin
        float gravityScale{1.0f};  // 1 falls as everything does, 0 floats, -1 rises
        bool lockRotation{false};  // never turns: stays upright, like a character
        bool continuous{false};    // for fast and small things (bullets): checks the whole path between steps, so it cannot pass through a wall; costs more

        friend constexpr bool operator==(const RigidBody&, const RigidBody&) = default;
    };

    // A sound that plays from the entity: it comes from where the entity is (its world place, so a child of a moving thing carries its sound along) and is heard from
    // the listener's side (see Audio). The engine starts it the frame it first sees the part, if `playOnStart`, and stops it when the entity or the part goes away;
    // Audio::playSource, stopSource and isSourcePlaying start, stop and ask it at other times. The numbers are read every frame, so changing them changes what is
    // heard; changing the sound or the bus starts it again.
    struct AudioSource {
        SoundHandle sound;
        float volume{1.0f};        // 0 to 4
        float pitch{1.0f};         // 0.1 to 4
        bool loop{false};
        bool playOnStart{true};
        bool spatial{true};        // false: the same in both ears, from wherever the entity is (music, a menu sound)
        AudioBus bus{AudioBus::Effects};
        float minDistance{1.0f};   // spatial: as loud as it gets this close
        float maxDistance{50.0f};  // spatial: silent from here on

        friend constexpr bool operator==(const AudioSource&, const AudioSource&) = default;
    };

    // The kinds of parts a Scene stores. The Scene works with them by kind (Scene::component, Scene::set, ...), so a new kind (a collider, a rigid body)
    // is one more value here and one more ComponentTraits below, not new functions on Scene. Every kind is a plain struct that can be copied byte by byte.
    enum class ComponentKind : uint32_t {
        Transform,
        MeshRenderer,
        Camera,
        DirectionalLight,
        PointLight,
        Collider,
        RigidBody,
        AudioSource,
    };

    // Which kind a struct is: ComponentTraits<PointLight>::kind. A type that is not a part has no traits, so `scene.component<Foo>(entity)` does not compile.
    template<typename Part>
    struct ComponentTraits;

    template<>
    struct ComponentTraits<Transform> {
        static constexpr ComponentKind kind = ComponentKind::Transform;
    };
    template<>
    struct ComponentTraits<MeshRenderer> {
        static constexpr ComponentKind kind = ComponentKind::MeshRenderer;
    };
    template<>
    struct ComponentTraits<CameraSettings> {
        static constexpr ComponentKind kind = ComponentKind::Camera;
    };
    template<>
    struct ComponentTraits<DirectionalLight> {
        static constexpr ComponentKind kind = ComponentKind::DirectionalLight;
    };
    template<>
    struct ComponentTraits<PointLight> {
        static constexpr ComponentKind kind = ComponentKind::PointLight;
    };
    template<>
    struct ComponentTraits<Collider> {
        static constexpr ComponentKind kind = ComponentKind::Collider;
    };
    template<>
    struct ComponentTraits<RigidBody> {
        static constexpr ComponentKind kind = ComponentKind::RigidBody;
    };

    template<>
    struct ComponentTraits<AudioSource> {
        static constexpr ComponentKind kind = ComponentKind::AudioSource;
    };

} // Lens
