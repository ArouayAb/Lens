#pragma once

#include <string>
#include <vector>
#include "CameraPath.hpp"

namespace Bench {

    // A solid thing in the world, as a box, for checking that a camera does not go through it.
    struct SolidBox {
        Lens::Vec3 min;
        Lens::Vec3 max;
        std::string name;
    };

    // What the camera does wrong at a moment: it is inside (or within `clearance` of) a solid, or it looks at a surface closer than `lookAhead`, which fills the picture with one wall.
    struct CameraClash {
        enum class Kind { Inside, TooClose };
        float time;
        Kind kind;
        std::string name;        // of the solid
        Lens::Vec3 position;
        Lens::Vec3 boxMin;       // the solid's box, to see what it is
        Lens::Vec3 boxMax;
    };

    // How the check goes: the path is sampled every `step` seconds for `seconds`; a camera nearer than `clearance` metres to a solid is Inside it, and one whose line of sight meets a solid within
    // `lookAhead` metres is TooClose. Flat solids (less than `flatHeight` tall: the ground, the roads) are not walls and are left out, so a camera low over a street is not a clash.
    struct CameraCheckSettings {
        float step{0.1f};
        float clearance{0.6f};
        float lookAhead{2.5f};
        float flatHeight{0.5f};
    };

    // Every moment at which the path goes wrong, in time order (one entry per moment and solid; a path that is clean gives none).
    [[nodiscard]] std::vector<CameraClash> checkCamera(const CameraPath& path, float seconds, const std::vector<SolidBox>& solids, const CameraCheckSettings& settings = {});

    // Whether a segment from `from` along the unit direction `direction` for `length` metres meets the box. Exposed for the tests.
    [[nodiscard]] bool segmentMeetsBox(const Lens::Vec3& from, const Lens::Vec3& direction, float length, const SolidBox& box);

} // Bench
