#pragma once

#include <array>
#include <cstdint>
#include <lens/scene/Components.hpp>
#include <lens/core/Math.hpp>
#include <vector>
#include "platform/files/ImageIO.hpp"

namespace Lens::Internal {

    // The light a probe keeps: an "ambient cube", the diffuse light that a surface gets from each of the six directions of the axes, as six colours (the order is +X, -X, +Y, -Y, +Z, -Z). A surface that faces
    // `n` gets the sum of the three that it faces, each weighted by the square of that component of `n` (so the weights add up to 1: a probe that sees the same light everywhere gives that light). The numbers
    // are already divided by pi, like the sky's (SphericalHarmonics.hpp): multiply by the surface's colour.
    struct AmbientCube {
        std::array<Vec3, 6> faces{};
    };

    // The pictures a probe takes: six, one along each axis, 90 degrees across, this many pixels on a side.
    inline constexpr uint32_t probeCaptureSize = 64;

    // Where the camera of one of the six pictures looks and which way is up in the picture. The faces are in the order of the ambient cube.
    struct ProbeFaceView {
        Vec3 forward;
        Vec3 up;
    };
    [[nodiscard]] ProbeFaceView probeFaceView(uint32_t face);

    // Adds one picture (`rgb`: linear light, three floats a pixel, `size` by `size`, row by row from the top) to a cube. Every pixel is a direction (the picture's, as the camera of `probeFaceView` saw it)
    // and a solid angle; what the six pictures add up to is the cosine-weighted average of the light that the probe saw. Start from an empty cube and add all six.
    void accumulateProbeFace(AmbientCube& cube, uint32_t face, const float* rgb, uint32_t size);

    // The light a surface that faces `normal` (length 1) gets from the cube. The shader (resources/shaders/include/probes.glsl) does the same.
    [[nodiscard]] Vec3 sampleAmbientCube(const AmbientCube& cube, const Vec3& normal);

    // How many probes a volume has, and whether it is one the engine can bake: a size that is more than 0 and a number, at least two probes along each axis, and no more than maxLightProbes together.
    [[nodiscard]] uint64_t probeCount(const LightProbeVolume& volume);
    [[nodiscard]] bool isValidVolume(const LightProbeVolume& volume);

    // Where probe (x, y, z) is, for a volume whose middle is `center`: the probes are on a grid from one corner of the box to the other, both included.
    [[nodiscard]] Vec3 probePosition(const LightProbeVolume& volume, const Vec3& center, uint32_t x, uint32_t y, uint32_t z);

    // The picture of all the probes, as the shader reads it: six texels a probe (one for each face of its cube), probe (x, y, z) at the texels from 6x to 6x + 5 of the row y + countY * z. So it is
    // 6 * countX wide and countY * countZ high. `cubes` are in the order x fastest, then y, then z.
    struct ProbeImageSize {
        uint32_t width;
        uint32_t height;
    };
    [[nodiscard]] ProbeImageSize probeImageSize(const LightProbeVolume& volume);
    [[nodiscard]] HdrImage probeImage(const LightProbeVolume& volume, const std::vector<AmbientCube>& cubes);

} // Lens::Internal
