#include "engine/lighting/ProbeMath.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace Lens::Internal {

    namespace {

        constexpr std::array<Vec3, 6> axes{{{1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}};

    } // namespace

    ProbeFaceView probeFaceView(uint32_t face)
    {
        switch (face) {
            case 0: return {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
            case 1: return {{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
            case 2: return {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}};
            case 3: return {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
            case 4: return {{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}};
            case 5: return {{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}};
            default: throw std::out_of_range("a probe has six faces");
        }
    }

    void accumulateProbeFace(AmbientCube& cube, uint32_t face, const float* rgb, uint32_t size)
    {
        const ProbeFaceView view = probeFaceView(face);
        const Vec3 right = cross(view.forward, view.up); // the camera looks down -z with +x to its right: forward x up is right
        const float pixel = 2.0f / static_cast<float>(size);
        for (uint32_t j = 0; j < size; ++j) {
            const float v = 1.0f - (static_cast<float>(j) + 0.5f) * pixel;
            for (uint32_t i = 0; i < size; ++i) {
                const float u = (static_cast<float>(i) + 0.5f) * pixel - 1.0f;
                const Vec3 direction = normalize(view.forward + right * u + view.up * v);
                // The solid angle of a square of the plane one unit away, seen from the middle: its area over the distance to it cubed.
                const float distanceSquared = 1.0f + u * u + v * v;
                const float solidAngle = pixel * pixel / (distanceSquared * std::sqrt(distanceSquared));
                const float* light = rgb + (static_cast<size_t>(j) * size + i) * 3;
                const Vec3 radiance{light[0], light[1], light[2]};
                for (size_t axis = 0; axis < 6; ++axis) {
                    const float cosine = dot(direction, axes[axis]);
                    if (cosine > 0.0f) cube.faces[axis] += radiance * (cosine * solidAngle / std::numbers::pi_v<float>);
                }
            }
        }
    }

    Vec3 sampleAmbientCube(const AmbientCube& cube, const Vec3& n)
    {
        const Vec3 weight{n.x * n.x, n.y * n.y, n.z * n.z};
        return cube.faces[n.x < 0.0f ? 1 : 0] * weight.x + cube.faces[n.y < 0.0f ? 3 : 2] * weight.y + cube.faces[n.z < 0.0f ? 5 : 4] * weight.z;
    }

    uint64_t probeCount(const LightProbeVolume& volume)
    {
        return static_cast<uint64_t>(volume.countX) * volume.countY * volume.countZ;
    }

    bool isValidVolume(const LightProbeVolume& volume)
    {
        const auto good = [](float value) { return std::isfinite(value) && value > 0.0f; };
        return good(volume.size.x) && good(volume.size.y) && good(volume.size.z) && volume.countX >= 2 && volume.countY >= 2 && volume.countZ >= 2 &&
               volume.countX <= maxLightProbes && volume.countY <= maxLightProbes && volume.countZ <= maxLightProbes && probeCount(volume) <= maxLightProbes;
    }

    Vec3 probePosition(const LightProbeVolume& volume, const Vec3& center, uint32_t x, uint32_t y, uint32_t z)
    {
        const auto along = [](uint32_t index, uint32_t count, float size, float middle) {
            return middle - size * 0.5f + size * (static_cast<float>(index) / static_cast<float>(count - 1));
        };
        return {along(x, volume.countX, volume.size.x, center.x), along(y, volume.countY, volume.size.y, center.y), along(z, volume.countZ, volume.size.z, center.z)};
    }

    ProbeImageSize probeImageSize(const LightProbeVolume& volume)
    {
        return {6 * volume.countX, volume.countY * volume.countZ};
    }

    HdrImage probeImage(const LightProbeVolume& volume, const std::vector<AmbientCube>& cubes)
    {
        if (!isValidVolume(volume)) throw std::invalid_argument("probeImage: the volume is not one that can be baked");
        if (cubes.size() != probeCount(volume)) throw std::invalid_argument("probeImage: a cube for every probe is needed");
        const ProbeImageSize size = probeImageSize(volume);
        HdrImage image;
        image.width = size.width;
        image.height = size.height;
        image.rgb.assign(static_cast<size_t>(size.width) * size.height * 3, 0.0f);
        size_t index = 0;
        for (uint32_t z = 0; z < volume.countZ; ++z) {
            for (uint32_t y = 0; y < volume.countY; ++y) {
                for (uint32_t x = 0; x < volume.countX; ++x, ++index) {
                    for (uint32_t face = 0; face < 6; ++face) {
                        const size_t texel = (static_cast<size_t>(y + volume.countY * z) * size.width + (x * 6 + face)) * 3;
                        const Vec3& light = cubes[index].faces[face];
                        image.rgb[texel] = light.x;
                        image.rgb[texel + 1] = light.y;
                        image.rgb[texel + 2] = light.z;
                    }
                }
            }
        }
        return image;
    }

} // Lens::Internal
