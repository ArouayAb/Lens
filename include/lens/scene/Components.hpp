#pragma once

#include <cstdint>
#include <lens/audio/Audio.hpp>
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

    // A light that shines in a cone from the entity's place, along the entity's forward direction (the way a camera on it would look): a torch, a stage light, a street lamp. Full light inside the
    // inner angle, fading to nothing at the outer one, and nothing beyond `radius`. Spot lights and point lights are drawn from the same list: together at most 128 (the nearest to the camera).
    // They cast no shadows yet.
    struct SpotLight {
        Color color{1.0f, 1.0f, 1.0f};
        float intensity{8.0f};
        float radius{15.0f};          // world units; the light has no effect further away
        float innerAngle{20.0f};      // the half angle of the cone of full light, in degrees (0 to 90)
        float outerAngle{35.0f};      // the half angle at which it has faded to nothing, in degrees (more than the inner one, up to 90)

        friend constexpr bool operator==(const SpotLight&, const SpotLight&) = default;
    };

    // The most light probes one volume can have (all axes together).
    inline constexpr uint32_t maxLightProbes = 4096;

    // A box of the world that holds a grid of light probes: points that know what light arrives from every direction, so that indirect light (the light that bounces: a red wall tints the floor beside it, a room
    // with a window is bright near it and dark at the back) reaches things that are not lit by the sun or a lamp directly. The box is centred on the entity's place and is not turned or scaled by it: `size` is
    // in metres in the world's axes.
    //
    // The probes start empty. `Engine::bakeLightProbes` fills them by looking at the scene from each probe in six directions, once (and again when it is called again: a moved light or wall is not seen
    // until then). Inside the box the baked light replaces the sky's and the ambient light for diffuse surfaces, blended out over one cell beyond its edge; outside that nothing changes. The first
    // volume that has been baked is the one used; the others are ignored.
    struct LightProbeVolume {
        Vec3 size{10.0f, 5.0f, 10.0f};   // metres
        uint32_t countX{5};              // probes along each axis, at least 2; the three multiplied at most maxLightProbes
        uint32_t countY{3};
        uint32_t countZ{5};
        float intensity{1.0f};           // multiplies the light the probes give: 0 turns it off, 1 as it was seen

        friend constexpr bool operator==(const LightProbeVolume&, const LightProbeVolume&) = default;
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

    // The most particles one emitter can have alive.
    inline constexpr uint32_t maxParticlesPerEmitter = 100000;

    // How a particle mixes with what is behind it.
    enum class ParticleBlend : uint8_t {
        Additive, // its light is added to what is behind (fire, sparks, magic, glows); no sorting needed, and light above 1 glows with bloom
        Alpha,    // it is put over what is behind by its opacity (smoke, dust, leaves); sorted from far to near within the emitter
    };

    // A stream of small dots, from where the entity is: fire, smoke, sparks, rain, magic. The engine makes them, moves them and draws them as dots that always face the camera, in one draw call for
    // each emitter; each lives for a time and then is gone. They are made in the world, so they stay where they were made when the entity moves (a torch carried across a room leaves a trail).
    // Every number is read every frame. The rate, the lifetime, the speed and the spread are for the particles that are made from then on; the rest (acceleration, drag, size, colour, blend) is for all of
    // them, the ones alive too. A frame longer than a tenth of a second counts as a tenth: a window that was being dragged does not make a burst.
    //
    // A particle is made at the entity's place going in a direction inside a cone around the entity's up (its +Y), at a speed between two numbers, lives between two times, and over its life goes
    // from `colorStart` to `colorEnd` (the colour and the opacity) and from `sizeStart` to `sizeEnd` (a size in metres). Light above 1 glows with bloom (see GraphicsSettings::bloom).
    struct ParticleEmitter {
        bool emitting{true};          // false: no new particles (the ones alive finish their lives)
        float rate{50.0f};            // particles a second
        float duration{0.0f};         // seconds of emitting from the moment it starts, then it stops (a burst: a high rate for a short time); 0 for ever. Starts again when `emitting` goes false and true
        uint32_t maxParticles{1000};  // alive at once, at most 100000: more wait until some end
        float lifetimeMin{0.5f};      // seconds
        float lifetimeMax{1.5f};
        float speedMin{1.0f};         // metres a second
        float speedMax{3.0f};
        float spread{25.0f};          // the half angle of the cone, in degrees: 0 goes straight up, 90 spreads in a half sphere, 180 in all directions
        Vec3 acceleration{0.0f, 0.0f, 0.0f}; // metres a second each second, in the world: (0, -9.81, 0) falls, (0, 2, 0) rises like smoke
        float drag{0.0f};             // the share of its speed a particle loses each second (0 none, 1 about two thirds)
        float sizeStart{0.2f};        // metres across, at birth
        float sizeEnd{0.05f};         // and at the end of its life
        Color colorStart{1.0f, 0.75f, 0.3f, 1.0f}; // the colour (linear light, brighter than 1 glows) and the opacity
        Color colorEnd{1.0f, 0.15f, 0.0f, 0.0f};
        ParticleBlend blend{ParticleBlend::Additive};
        uint32_t seed{1};             // the random numbers of this emitter: the same seed, the same particles

        friend constexpr bool operator==(const ParticleEmitter&, const ParticleEmitter&) = default;
    };

    // Fog: the air between the camera and what it sees, which takes the colour out of things and puts its own in, more the farther they are. A part of the scene, like its ambient light
    // (Scene::setFog); there is none by default. How much of a thing's own colour is left at a distance `d` metres from the camera is exp(-(density * (d - start))^2): none lost before `start`, then
    // faster and faster (the way real fog looks, and cheap).
    //
    // With `heightFalloff` the fog is thicker low and thinner high: the density at the middle of the way from the camera to the thing is multiplied by exp(-heightFalloff * height), so a valley fills
    // with mist and the hills above it are clear. (An approximation: the height is taken at one place, the middle of the way.) The sky is not fogged, so make the fog's colour that of the horizon.
    // Particles fade into it.
    struct Fog {
        Color color{0.7f, 0.78f, 0.88f}; // linear light, like the lights' colours
        float density{0.0f};             // per metre: 0 is no fog at all; 0.01 is a haze that hides things at a hundred metres, 0.05 a thick fog
        float start{0.0f};               // metres from the camera: nearer than this there is none
        float heightFalloff{0.0f};       // per metre of height: 0 is the same at every height, 0.1 is gone ten metres up (for the density)

        friend constexpr bool operator==(const Fog&, const Fog&) = default;
    };

    // The kinds of parts a Scene stores. The Scene works with them by kind (Scene::component, Scene::set, ...), so a new kind (a collider, a rigid body)
    // is one more value here and one more ComponentTraits below, not new functions on Scene. Every kind is a plain struct that can be copied byte by byte.
    enum class ComponentKind : uint32_t {
        Transform,
        MeshRenderer,
        Camera,
        DirectionalLight,
        PointLight,
        SpotLight,
        LightProbeVolume,
        Collider,
        RigidBody,
        AudioSource,
        ParticleEmitter,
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
    struct ComponentTraits<SpotLight> {
        static constexpr ComponentKind kind = ComponentKind::SpotLight;
    };
    template<>
    struct ComponentTraits<LightProbeVolume> {
        static constexpr ComponentKind kind = ComponentKind::LightProbeVolume;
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

    template<>
    struct ComponentTraits<ParticleEmitter> {
        static constexpr ComponentKind kind = ComponentKind::ParticleEmitter;
    };

} // Lens
