#pragma once

#include <lens/core/Geometry.hpp>
#include <vector>

namespace Bench {

    // The sea as a sum of Gerstner waves (each point goes round in a circle as a wave passes, so the crests are sharp and the troughs wide, the way sea waves are). The field repeats every `patchSize`
    // metres in x and z, so patches of it tile the sea without a seam, and every `period` seconds in time, so a loop of keyframes has no jump: the wave vectors are whole numbers of turns over the patch
    // and the frequencies are whole numbers of turns over the period.
    struct WaveComponent {
        int turnsX;        // how many wavelengths fit in the patch along x (and along z): the wave goes along (turnsX, turnsZ)
        int turnsZ;
        float amplitude;   // metres, before the field's height scale
        float steepness;   // 0 (a sine) to 1 (a crest that comes to a point): how much the points move sideways
        int cycles;        // how many times it goes by in a period
        float phase;       // radians
    };

    struct WaveField {
        float patchSize{128.0f};
        float period{4.0f};
        float heightScale{1.0f};
        std::vector<WaveComponent> waves;
    };

    // The sea of the cove: a long swell, cross waves and a chop on top, twelve in all, from 128 metres down to 9.
    [[nodiscard]] WaveField coveSea(float heightScale = 1.0f);

    struct SeaPoint {
        Lens::Vec3 position; // where the point of the water that rests at (x, z) is at `time`
        Lens::Vec3 normal;   // which way the surface faces there, length 1
    };

    // The point of the sea that is at rest at (x, z), at `time` seconds.
    [[nodiscard]] SeaPoint seaPoint(const WaveField& field, float x, float z, float time);

    // The height of the sea at (x, z), found by following the sideways movement back to the rest place (a few steps are enough): what a floating thing sits on.
    [[nodiscard]] float seaHeightAt(const WaveField& field, float x, float z, float time);

    // A patch of the sea, `cells` by `cells` squares, `patchSize` across and centred on the origin, at `time`. The edges of two patches that are next to each other are the same points. The texture
    // repeats once every `tileMeters`. The engine works out the tangents.
    [[nodiscard]] Lens::MeshData seaPatch(const WaveField& field, int cells, float time, float tileMeters);

} // Bench
