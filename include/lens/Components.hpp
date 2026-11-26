#pragma once

#include <cstdint>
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
            // Scale first, then rotate, then move (the rightmost applies first).
            return Mat4::translation(position) * Mat4::rotation(rotation) * Mat4::scaling(scale);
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
    // The scene draws up to 16 of them at a time (the ones closest to the camera).
    struct PointLight {
        Color color{1.0f, 1.0f, 1.0f};
        float intensity{4.0f};
        float radius{8.0f};                  // world units; the light has no effect further away
    };

    // The kinds of parts a Scene stores. The Scene works with them by kind (Scene::component, Scene::set, ...), so a new kind (a collider, a rigid body)
    // is one more value here and one more ComponentTraits below, not new functions on Scene. Every kind is a plain struct that can be copied byte by byte.
    enum class ComponentKind : uint32_t {
        Transform,
        MeshRenderer,
        Camera,
        DirectionalLight,
        PointLight,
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

} // Lens
