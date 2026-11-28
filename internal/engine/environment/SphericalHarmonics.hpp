#pragma once

#include <array>
#include <functional>
#include <lens/core/Math.hpp>

namespace Lens::Internal {

    // Nine numbers per colour channel that describe how much light a sky gives a surface, whichever way the surface faces (spherical harmonics of
    // order 2, the first nine terms). This is what makes the soft light from all around cheap: nine coefficients and a few multiplications instead of
    // a picture to blur. The coefficients here already include the cosine weighting of a surface and the division by pi, so for a surface that faces
    // `normal` the light that arrives, as a number to multiply by its colour, is the sum of coefficient times basis for the nine terms (see below).
    struct ShCoefficients {
        std::array<Vec3, 9> terms{};
    };

    // The nine basis functions at a direction of length 1 (in the order of the coefficients).
    [[nodiscard]] std::array<float, 9> shBasis(const Vec3& direction);

    // The diffuse light a surface that faces `normal` gets from the sky the coefficients describe: for a sky of one colour everywhere, that colour.
    [[nodiscard]] Vec3 irradianceOverPi(const ShCoefficients& coefficients, const Vec3& normal);

    // Works the coefficients out for a sky given as a function of the direction (radiance seen in that direction), by adding up what it gives in a
    // grid of `rows` by 2 * `rows` directions over the whole sphere, each weighted by the part of the sphere it stands for.
    [[nodiscard]] ShCoefficients projectSky(const std::function<Vec3(const Vec3&)>& radiance, int rows = 64);

} // Lens::Internal
