#pragma once

#include <lens/core/Math.hpp>
#include "util/Log.hpp"

namespace Lens::Internal {

    // A camera looking at a point. It only does math; it knows nothing about the graphics API.
    struct Camera {
        Vec3 position{0.0f, 1.5f, 4.0f};
        Vec3 target{0.0f, 0.0f, 0.0f};
        Vec3 up{0.0f, 1.0f, 0.0f};
        Angle fovY{Angle::degrees(50.0f)}; // the full vertical opening angle
        float nearPlane{0.1f};
        float farPlane{100.0f};

        // World space -> camera space (the camera sits at the origin looking down -Z).
        [[nodiscard]] Mat4 view() const { return Mat4::lookAt(position, target, up); }

        // Camera space -> clip space. The aspect ratio (width / height) squeezes the image so shapes keep
        // their proportions whatever the window shape is.
        [[nodiscard]] Mat4 projection(float aspect) const
        {
            LENS_LOG_BEGIN(trace, "Camera::projection", aspect);
            Mat4 projection = Mat4::perspective(fovY, aspect, nearPlane, farPlane);
            // Our projection follows the OpenGL convention where clip-space Y points up. Vulkan's points down,
            // so flip it.
            projection[1][1] *= -1.0f;
            { LENS_LOG_END(trace, "Camera::projection", projection); return projection; }
        }
    };

} // Lens::Internal
