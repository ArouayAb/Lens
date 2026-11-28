#include "Waves.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Bench {

    using Lens::Vec3;

    namespace {

        constexpr float twoPi = 2.0f * std::numbers::pi_v<float>;

    } // namespace

    WaveField coveSea(float heightScale)
    {
        WaveField field;
        field.heightScale = heightScale;
        field.waves = {
                {0, 1, 0.34f, 0.5f, 1, 0.3f},  {1, 1, 0.27f, 0.55f, 1, 1.9f},  {-1, 2, 0.21f, 0.6f, 1, 4.1f}, {2, 3, 0.14f, 0.6f, 2, 2.2f},  {-2, 3, 0.12f, 0.6f, 2, 5.3f}, {3, 5, 0.085f, 0.65f, 2, 0.9f},
                {-4, 5, 0.075f, 0.65f, 3, 3.3f}, {5, 7, 0.05f, 0.7f, 3, 5.9f}, {-6, 8, 0.04f, 0.7f, 3, 1.2f}, {7, 9, 0.03f, 0.7f, 4, 4.6f}, {-8, 11, 0.025f, 0.7f, 4, 2.7f}, {11, 10, 0.02f, 0.7f, 4, 0.4f}};
        return field;
    }

    SeaPoint seaPoint(const WaveField& field, float x, float z, float time)
    {
        const float n = static_cast<float>(field.waves.size());
        float px = x, py = 0.0f, pz = z;
        float nx = 0.0f, ny = 1.0f, nz = 0.0f;
        for (const WaveComponent& wave : field.waves) {
            const float kx = twoPi * static_cast<float>(wave.turnsX) / field.patchSize;
            const float kz = twoPi * static_cast<float>(wave.turnsZ) / field.patchSize;
            const float k = std::sqrt(kx * kx + kz * kz);
            if (k <= 0.0f) continue;
            const float dx = kx / k;
            const float dz = kz / k;
            const float omega = twoPi * static_cast<float>(wave.cycles) / field.period;
            const float theta = kx * x + kz * z - omega * time + wave.phase;
            const float amplitude = wave.amplitude * field.heightScale;
            // How far a point moves sideways: steepness 1 is the sharpest crest that does not loop, shared out between the waves. (The amplitude cancels out of it, so a flat sea is no trouble.)
            const float sideways = wave.steepness / (k * n);
            const float c = std::cos(theta);
            const float s = std::sin(theta);
            px += sideways * dx * c;
            pz += sideways * dz * c;
            py += amplitude * s;
            nx -= dx * k * amplitude * c;
            nz -= dz * k * amplitude * c;
            ny -= wave.steepness / n * s; // the sideways movement times k times the amplitude
        }
        return {{px, py, pz}, normalize(Vec3{nx, ny, nz})};
    }

    float seaHeightAt(const WaveField& field, float x, float z, float time)
    {
        // The point that rests at (x0, z0) is at (x0, z0) plus its sideways movement: find the x0, z0 that end up at (x, z) by moving back by how far they moved.
        float x0 = x, z0 = z;
        for (int i = 0; i < 4; ++i) {
            const SeaPoint p = seaPoint(field, x0, z0, time);
            x0 += x - p.position.x;
            z0 += z - p.position.z;
        }
        return seaPoint(field, x0, z0, time).position.y;
    }

    Lens::MeshData seaPatch(const WaveField& field, int cells, float time, float tileMeters)
    {
        Lens::MeshData mesh;
        cells = std::max(cells, 1);
        const int side = cells + 1;
        mesh.vertices.reserve(static_cast<size_t>(side) * static_cast<size_t>(side));
        const float half = field.patchSize * 0.5f;
        for (int j = 0; j < side; ++j) {
            for (int i = 0; i < side; ++i) {
                const float x = -half + field.patchSize * static_cast<float>(i) / static_cast<float>(cells);
                const float z = -half + field.patchSize * static_cast<float>(j) / static_cast<float>(cells);
                const SeaPoint p = seaPoint(field, x, z, time);
                // The texture goes with the rest place, not the moved one, so it does not slide over the surface within a frame.
                mesh.vertices.push_back({p.position, p.normal, {x / tileMeters, z / tileMeters}, {}});
            }
        }
        mesh.indices.reserve(static_cast<size_t>(cells) * static_cast<size_t>(cells) * 6);
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                const uint32_t a = static_cast<uint32_t>(j * side + i);        // back left (z grows toward the camera: row j + 1 is nearer)
                const uint32_t b = a + 1;                                      // back right
                const uint32_t c = a + static_cast<uint32_t>(side);            // front left
                const uint32_t d = c + 1;                                      // front right
                // Counter-clockwise seen from above: front left, front right, back right, back left.
                mesh.indices.insert(mesh.indices.end(), {c, d, b, c, b, a});
            }
        }
        return mesh;
    }

} // Bench
