#pragma once

#include <lens/core/Math.hpp>
#include <random>
#include <vector>

namespace Bench {

    // Where things go when a street is dressed: points along a line (a row of lamps, benches, parking meters), in an area (litter, weeds), around a spot (a pile of rubbish). Each point has the way it turns
    // and a scale. Everything is drawn from the random numbers it is given, which are the same on every machine for the same seed.
    struct Spot {
        Lens::Vec3 position;
        float yawDegrees;
        float scale;
    };

    // A number from 0 up to but not including 1 that is the same on every machine (the standard distributions are not: the same seed would dress another street elsewhere).
    [[nodiscard]] float unitRandom(std::mt19937& random);

    // From `low` to `high`.
    [[nodiscard]] float randomBetween(std::mt19937& random, float low, float high);

    struct LineSpec {
        float spacing{10.0f};         // metres between points
        float spacingJitter{0.0f};    // each gap is changed by up to this share of itself (0.3: from 70% to 130%)
        float sideOffset{0.0f};       // metres to the left of the line's direction (right is negative)
        float sideJitter{0.0f};       // each point moves sideways by up to this many metres
        float yawDegrees{0.0f};       // the way each faces, from the line's direction: 0 along it, 90 to its left
        float yawJitter{0.0f};        // degrees, either way
        float scaleJitter{0.0f};      // scale from 1 - this to 1 + this
    };

    // Points along the segment from `a` to `b`, the first half a gap from `a`: a row of things beside a street. The height is a's, then b's, in proportion.
    [[nodiscard]] std::vector<Spot> alongLine(const Lens::Vec3& a, const Lens::Vec3& b, const LineSpec& spec, std::mt19937& random);

    // Up to `count` points in the rectangle from (x0, z0) to (x1, z1) at height y, none nearer to another than `minDistance` (found by throwing darts: a crowded rectangle gets fewer than asked, never an
    // overlap). Each turns any way, and the scale is 1 plus or minus `scaleJitter`.
    [[nodiscard]] std::vector<Spot> scatterRect(float x0, float z0, float x1, float z1, float y, int count, float minDistance, float scaleJitter, std::mt19937& random);

    // `count` points around `centre`, thick in the middle and thinner to the edge (the distance from the centre is the square of a random number times `radius`), each turned any way.
    [[nodiscard]] std::vector<Spot> cluster(const Lens::Vec3& centre, float radius, int count, float scaleJitter, std::mt19937& random);

} // Bench
