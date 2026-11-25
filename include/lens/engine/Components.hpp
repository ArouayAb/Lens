#pragma once

#include <lens/core/Math.hpp>
#include <lens/engine/Handle.hpp>
#include <string>

// Components are plain data attached to entities. Systems (the renderer, scripts) read and change them.

namespace Lens::Engine {

    struct Name {
        std::string value;
    };

    // Where an entity is, how it is turned and how big it is, relative to the world.
    struct Transform {
        Vec3 position{0.0f, 0.0f, 0.0f};
        Quat rotation{}; // no rotation
        Vec3 scale{1.0f, 1.0f, 1.0f};

        // Local space -> world space.
        [[nodiscard]] Mat4 matrix() const;
        // The direction the entity faces. A camera looks along its forward direction (-Z).
        [[nodiscard]] Vec3 forward() const { return rotation * Vec3{0.0f, 0.0f, -1.0f}; }
        [[nodiscard]] Vec3 right() const { return rotation * Vec3{1.0f, 0.0f, 0.0f}; }
        [[nodiscard]] Vec3 up() const { return rotation * Vec3{0.0f, 1.0f, 0.0f}; }

        // Splits a matrix back into position, rotation and scale (assumes no shear and positive scale).
        [[nodiscard]] static Transform fromMatrix(const Mat4& matrix);
    };

    // Draw this entity: a mesh with a material. An invalid material means "the default material".
    struct MeshRenderer {
        MeshHandle mesh;
        MaterialHandle material;
    };

    // Makes an entity a camera. Its Transform says where it is and where it looks.
    struct CameraComponent {
        Angle fovY{Angle::degrees(50.0f)}; // the full vertical opening angle
        float nearPlane{0.1f};
        float farPlane{100.0f};
    };

    // A light that shines in one direction everywhere (like the sun).
    struct DirectionalLight {
        Vec3 direction{-0.5f, -1.0f, -0.3f}; // direction the light travels
    };

} // Lens::Engine
