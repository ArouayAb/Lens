#include "engine/render/ProbeBaker.hpp"

#include <cmath>
#include <stdexcept>
#include "engine/render/Renderer.hpp"
#include "engine/passes/ScenePass.hpp"

namespace Lens::Internal {

    namespace {

        // How the scene is drawn for a bake: as a game would see it, in HDR, a few stops darker so that bright light is not cut by the 8 bits of the picture, with the sun's shadows and nothing that is made for the
        // eye (glow, blur, reflections, occlusion, the grade): those are not light.
        RenderSettings bakeSettings(float reach)
        {
            RenderSettings settings;
            settings.samples = 1;
            settings.hdr = true;
            settings.exposureStops = probeCaptureStops;
            settings.toneMapper = ToneMapper::Linear;
            settings.shadows = ShadowQuality::Medium;
            settings.shadowCascades = 1;
            settings.shadowDistance = std::max(reach, 10.0f);
            settings.environmentLighting = true;
            return settings;
        }

        // The byte that the background colour comes out as in a picture of a bake: a direction that shows it saw nothing.
        uint8_t backgroundByte(float channel)
        {
            const float seen = channel * std::exp2(probeCaptureStops);
            return static_cast<uint8_t>(std::round(Color::linearToSrgb(seen) * 255.0f));
        }

    } // namespace

    float probeLightOf(uint8_t value)
    {
        return Color::srgbToLinear(static_cast<float>(value) / 255.0f) * std::exp2(-probeCaptureStops);
    }

    HdrImage bakeProbes(Rhi::Device& device, const AssetsImpl& assets, const SceneImpl& scene, const LightProbeVolume& volume, const Vec3& center, const LightProbes* previous)
    {
        if (!isValidVolume(volume)) throw std::invalid_argument("bakeProbes: the volume is not one that can be baked (a size, and at least two probes on each axis, at most " + std::to_string(maxLightProbes) + " together)");

        const float reach = length(volume.size) * 2.0f;
        auto target = device.createOffscreenTarget({probeCaptureSize, probeCaptureSize});
        Renderer renderer(device, *target, assets, bakeSettings(reach));
        renderer.setLightProbes(previous);

        // What an empty direction shows when the scene has no sky: the clear colour, which is not light. It is taken to be the scene's ambient light instead.
        const bool hasSky = scene.environment().valid();
        const Color ambient = scene.ambient();
        const uint8_t background[3] = {backgroundByte(backgroundColor[0]), backgroundByte(backgroundColor[1]), backgroundByte(backgroundColor[2])};

        std::vector<AmbientCube> cubes;
        cubes.reserve(static_cast<size_t>(probeCount(volume)));
        std::vector<float> light(static_cast<size_t>(probeCaptureSize) * probeCaptureSize * 3);
        for (uint32_t z = 0; z < volume.countZ; ++z) {
            for (uint32_t y = 0; y < volume.countY; ++y) {
                for (uint32_t x = 0; x < volume.countX; ++x) {
                    const Vec3 position = probePosition(volume, center, x, y, z);
                    AmbientCube cube;
                    for (uint32_t face = 0; face < 6; ++face) {
                        const ProbeFaceView view = probeFaceView(face);
                        Camera camera;
                        camera.position = position;
                        camera.target = position + view.forward;
                        camera.up = view.up;
                        camera.fovY = Angle::degrees(90.0f);
                        camera.nearPlane = 0.05f;
                        camera.farPlane = std::max(reach, 100.0f);
                        renderer.setCameraOverride(&camera);
                        renderer.drawFrame(scene);
                        const ImageData picture = target->readback();
                        for (size_t pixel = 0; pixel < static_cast<size_t>(probeCaptureSize) * probeCaptureSize; ++pixel) {
                            const uint8_t* bytes = &picture.pixels[pixel * 4];
                            const bool empty = !hasSky && std::abs(static_cast<int>(bytes[0]) - background[0]) <= 1 && std::abs(static_cast<int>(bytes[1]) - background[1]) <= 1 &&
                                               std::abs(static_cast<int>(bytes[2]) - background[2]) <= 1;
                            light[pixel * 3] = empty ? ambient.r : probeLightOf(bytes[0]);
                            light[pixel * 3 + 1] = empty ? ambient.g : probeLightOf(bytes[1]);
                            light[pixel * 3 + 2] = empty ? ambient.b : probeLightOf(bytes[2]);
                        }
                        accumulateProbeFace(cube, face, light.data(), probeCaptureSize);
                    }
                    cubes.push_back(cube);
                }
            }
        }
        renderer.setCameraOverride(nullptr);
        return probeImage(volume, cubes);
    }

} // Lens::Internal
