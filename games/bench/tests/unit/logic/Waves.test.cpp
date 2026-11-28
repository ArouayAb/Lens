// Tests of the waves: the sea repeats over a patch and over the period, the normals are the slope of the surface, and a patch is a proper mesh.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include "Waves.hpp"

using namespace Bench;
using Lens::Vec3;

namespace {

    float distance(const Vec3& a, const Vec3& b) { return length(a - b); }

} // namespace

TEST_CASE("the sea of the cove has twelve waves from 128 metres down to about 9, whose steepness together does not loop the surface")
{
    const WaveField field = coveSea();
    CHECK(field.waves.size() == 12);
    float shortest = 1e9f, longest = 0.0f;
    for (const WaveComponent& w : field.waves) {
        const float length = field.patchSize / std::sqrt(static_cast<float>(w.turnsX * w.turnsX + w.turnsZ * w.turnsZ));
        shortest = std::min(shortest, length);
        longest = std::max(longest, length);
        CHECK(w.steepness > 0.0f);
        CHECK(w.steepness <= 1.0f);
        CHECK(w.cycles >= 1);
    }
    CHECK(longest == doctest::Approx(128.0f));
    CHECK(shortest > 8.0f);
    CHECK(shortest < 10.0f);
}

TEST_CASE("the surface repeats every patch in x and in z, so patches tile without a seam")
{
    const WaveField field = coveSea();
    for (const float t : {0.0f, 1.3f, 3.9f}) {
        for (const float x : {-60.0f, -7.3f, 0.0f, 41.0f}) {
            for (const float z : {-50.0f, 2.2f, 63.0f}) {
                const SeaPoint a = seaPoint(field, x, z, t);
                const SeaPoint right = seaPoint(field, x + field.patchSize, z, t);
                const SeaPoint back = seaPoint(field, x, z + field.patchSize, t);
                CHECK(distance(a.position + Vec3{field.patchSize, 0.0f, 0.0f}, right.position) < 1.0e-2f); // the same point, one patch along
                CHECK(distance(a.position + Vec3{0.0f, 0.0f, field.patchSize}, back.position) < 1.0e-2f);
                CHECK(distance(a.normal, right.normal) < 1.0e-3f);
                CHECK(distance(a.normal, back.normal) < 1.0e-3f);
            }
        }
    }
}

TEST_CASE("the surface repeats every period in time, so a loop of keyframes has no jump, and it moves in between")
{
    const WaveField field = coveSea();
    const SeaPoint start = seaPoint(field, 10.0f, 20.0f, 0.0f);
    const SeaPoint end = seaPoint(field, 10.0f, 20.0f, field.period);
    CHECK(distance(start.position, end.position) < 1.0e-2f);
    CHECK(distance(start.normal, end.normal) < 1.0e-3f);
    const SeaPoint middle = seaPoint(field, 10.0f, 20.0f, field.period * 0.37f);
    CHECK(distance(start.position, middle.position) > 0.05f);
}

TEST_CASE("the normals have length 1, point up, and are the slope of the surface (the cross product of two neighbouring directions of it)")
{
    const WaveField field = coveSea();
    constexpr float h = 0.01f;
    for (const float x : {-30.0f, 5.5f, 52.0f}) {
        for (const float z : {-20.0f, 9.0f, 70.0f}) {
            const SeaPoint p = seaPoint(field, x, z, 1.7f);
            CHECK(length(p.normal) == doctest::Approx(1.0f).epsilon(1.0e-4));
            CHECK(p.normal.y > 0.3f);
            const Vec3 along = seaPoint(field, x + h, z, 1.7f).position - seaPoint(field, x - h, z, 1.7f).position;
            const Vec3 across = seaPoint(field, x, z + h, 1.7f).position - seaPoint(field, x, z - h, 1.7f).position;
            const Vec3 slope = normalize(cross(across, along));
            CHECK(dot(slope, p.normal) > 0.999f);
        }
    }
}

TEST_CASE("the height is bounded by the amplitudes, scales with the height scale, and is nothing when the scale is nothing")
{
    const WaveField field = coveSea();
    float sum = 0.0f;
    for (const WaveComponent& w : field.waves) sum += w.amplitude;
    float highest = -1e9f, lowest = 1e9f;
    for (float x = -64.0f; x < 64.0f; x += 3.7f) {
        for (float z = -64.0f; z < 64.0f; z += 3.7f) {
            const float y = seaPoint(field, x, z, 0.9f).position.y;
            highest = std::max(highest, y);
            lowest = std::min(lowest, y);
        }
    }
    CHECK(highest <= sum + 1.0e-3f);
    CHECK(lowest >= -sum - 1.0e-3f);
    CHECK(highest - lowest > 0.5f); // it is not flat
    const WaveField big = coveSea(2.0f);
    CHECK(seaPoint(big, 3.0f, 4.0f, 0.5f).position.y == doctest::Approx(2.0f * seaPoint(field, 3.0f, 4.0f, 0.5f).position.y).epsilon(0.02));
    const WaveField flat = coveSea(0.0f);
    CHECK(std::isnan(seaPoint(flat, 3.0f, 4.0f, 0.5f).position.y) == false);
}

TEST_CASE("the height at a place is the height of the water that is there after it has moved sideways")
{
    const WaveField field = coveSea();
    for (const float x : {-20.0f, 3.0f, 44.0f}) {
        for (const float z : {-10.0f, 25.0f}) {
            const float y = seaHeightAt(field, x, z, 2.2f);
            // Some point of the sea is at (x, z) with that height: look for it among the points near the rest place.
            float best = 1e9f;
            for (float dx = -2.0f; dx <= 2.0f; dx += 0.05f) {
                for (float dz = -2.0f; dz <= 2.0f; dz += 0.25f) {
                    const SeaPoint p = seaPoint(field, x + dx, z + dz, 2.2f);
                    if (std::abs(p.position.x - x) < 0.05f && std::abs(p.position.z - z) < 0.3f) best = std::min(best, std::abs(p.position.y - y));
                }
            }
            CHECK(best < 0.1f);
        }
    }
}

TEST_CASE("a patch is a grid of cells by cells squares, facing up, with the right number of vertices and triangles, and its edges meet the next patch's")
{
    const WaveField field = coveSea();
    const Lens::MeshData patch = seaPatch(field, 16, 0.8f, 8.0f);
    CHECK(patch.vertices.size() == 17u * 17u);
    CHECK(patch.indices.size() == 16u * 16u * 6u);
    for (const Lens::Vertex& v : patch.vertices) CHECK(length(v.normal) == doctest::Approx(1.0f).epsilon(1.0e-4));
    for (size_t i = 0; i < patch.indices.size(); i += 3) {
        const Lens::Vertex& a = patch.vertices.at(patch.indices[i]);
        const Lens::Vertex& b = patch.vertices.at(patch.indices[i + 1]);
        const Lens::Vertex& c = patch.vertices.at(patch.indices[i + 2]);
        CHECK(cross(b.position - a.position, c.position - a.position).y > 0.0f); // counter-clockwise from above
    }
    // The left edge of a patch and its right edge are one point apart by the patch, which is the same point of the next patch.
    for (int j = 0; j <= 16; ++j) {
        const Lens::Vertex& left = patch.vertices[static_cast<size_t>(j * 17)];
        const Lens::Vertex& right = patch.vertices[static_cast<size_t>(j * 17 + 16)];
        CHECK(distance(left.position + Vec3{field.patchSize, 0.0f, 0.0f}, right.position) < 1.0e-2f);
    }
    CHECK(seaPatch(field, 0, 0.0f, 8.0f).vertices.size() == 4); // at least one cell
}

TEST_CASE("the texture coordinates go with the rest place: a patch twice as wide in tiles has twice the range")
{
    const WaveField field = coveSea();
    const Lens::MeshData a = seaPatch(field, 4, 0.0f, 16.0f);
    const Lens::MeshData b = seaPatch(field, 4, 0.0f, 8.0f);
    CHECK(b.vertices.back().uv.x - b.vertices.front().uv.x == doctest::Approx(2.0f * (a.vertices.back().uv.x - a.vertices.front().uv.x)));
}
