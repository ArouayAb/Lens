#pragma once

#include <lens/core/Math.hpp>
#include <vector>

namespace Bench {

    // A place and a way of looking, at a moment of a scene.
    struct CameraKey {
        float time;          // seconds into the scene
        Lens::Vec3 position;
        Lens::Vec3 target;   // what the camera looks at
        float fovDegrees{55.0f};
    };

    struct CameraPose {
        Lens::Vec3 position;
        Lens::Vec3 target;
        float fovDegrees;
    };

    // The route of the camera through a scene: a smooth curve through keys (a Catmull-Rom spline, so it passes through every key and has no corner), worked out from the time alone, so every run
    // films the same pictures. Before the first key and after the last it stays there. A path of one key stands still.
    class CameraPath {
    public:
        explicit CameraPath(std::vector<CameraKey> keys);

        [[nodiscard]] CameraPose at(float time) const;

        // The time of the last key.
        [[nodiscard]] float duration() const;

        [[nodiscard]] const std::vector<CameraKey>& keys() const { return keys_; }

    private:
        std::vector<CameraKey> keys_; // in order of time
    };

} // Bench
