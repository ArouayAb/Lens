#pragma once

#include <lens/Handles.hpp>
#include <lens/core/Math.hpp>

// The parts an entity can have. They are plain data; the Scene stores them, the renderer and your scripts use them.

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
    struct DirectionalLight {
        Vec3 direction{-0.5f, -1.0f, -0.3f}; // direction the light travels
    };

} // Lens
