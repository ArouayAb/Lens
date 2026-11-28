#pragma once

#include <lens/scene/Components.hpp>
#include <lens/core/Math.hpp>
#include <vector>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/lighting/LightProbes.hpp"
#include "engine/lighting/ProbeMath.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "platform/files/ImageIO.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // How much darker the pictures of a bake are taken than they are seen (in stops, so that 8-bit pictures hold light up to 2^4 times white): the bake turns them back.
    inline constexpr float probeCaptureStops = -4.0f;

    // The light of a picture of a bake: an 8-bit sRGB value of the picture, as the light it stood for (the capture was made `probeCaptureStops` darker).
    [[nodiscard]] float probeLightOf(uint8_t value);

    // Fills the probes of a volume by looking at the scene from each probe in six directions, with a renderer of its own (so the scene looks as it does to the game's camera: its lights, shadows, fog and sky),
    // and keeping the diffuse light of each direction (see ProbeMath). `center` is where the volume's middle is. With `previous` (the probes of an earlier bake) the pictures are lit by them too, which
    // is a second bounce of light. A direction that sees nothing (no sky, no surface) is taken to be the scene's ambient light. Returns the picture of the probes (ProbeMath's probeImage).
    //
    // It draws probeCount * 6 pictures of probeCaptureSize pixels and reads each back: a second or two for a hundred probes. Throws std::invalid_argument for a volume that cannot be baked.
    [[nodiscard]] HdrImage bakeProbes(Rhi::Device& device, const AssetsImpl& assets, const SceneImpl& scene, const LightProbeVolume& volume, const Vec3& center, const LightProbes* previous);

} // Lens::Internal
