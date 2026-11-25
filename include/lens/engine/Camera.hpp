#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Lens::Engine {

    // A camera looking at a point. It only does math; it knows nothing about the graphics API.
    struct Camera {
        glm::vec3 position{0.0f, 1.5f, 4.0f};
        glm::vec3 target{0.0f, 0.0f, 0.0f};
        glm::vec3 up{0.0f, 1.0f, 0.0f};
        float fovYDegrees{50.0f};
        float nearPlane{0.1f};
        float farPlane{100.0f};

        // World space -> camera space (the camera sits at the origin looking down -Z).
        [[nodiscard]] glm::mat4 view() const { return glm::lookAt(position, target, up); }

        // Camera space -> clip space. The aspect ratio (width / height) squeezes the image so shapes keep
        // their proportions whatever the window shape is.
        [[nodiscard]] glm::mat4 projection(float aspect) const
        {
            glm::mat4 projection = glm::perspective(glm::radians(fovYDegrees), aspect, nearPlane, farPlane);
            // GLM follows OpenGL, where clip-space Y points up. Vulkan's points down, so flip it.
            projection[1][1] *= -1.0f;
            return projection;
        }
    };

} // Lens::Engine
