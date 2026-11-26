#include "engine/SphericalHarmonics.hpp"
#include "util/Log.hpp"

#include <cmath>

namespace Lens::Internal {

    std::array<float, 9> shBasis(const Vec3& d)
    {
        LENS_LOG_BEGIN(trace, "shBasis", d);
        const std::array<float, 9> basis{0.282095f,
                                         0.488603f * d.y, 0.488603f * d.z, 0.488603f * d.x,
                                         1.092548f * d.x * d.y, 1.092548f * d.y * d.z, 0.315392f * (3.0f * d.z * d.z - 1.0f), 1.092548f * d.x * d.z,
                                         0.546274f * (d.x * d.x - d.y * d.y)};
        LENS_RETURN(trace, "shBasis", basis);
    }

    Vec3 irradianceOverPi(const ShCoefficients& coefficients, const Vec3& normal)
    {
        LENS_LOG_BEGIN(trace, "irradianceOverPi", coefficients, normal);
        const std::array<float, 9> basis = shBasis(normal);
        Vec3 sum{};
        for (size_t i = 0; i < 9; ++i) sum = sum + coefficients.terms[i] * basis[i];
        LENS_RETURN(trace, "irradianceOverPi", sum);
    }

    ShCoefficients projectSky(const std::function<Vec3(const Vec3&)>& radiance, int rows)
    {
        LENS_LOG_BEGIN(debug, "projectSky", rows);
        ShCoefficients result;
        constexpr float pi = 3.14159265358979f;
        const int columns = rows * 2;
        for (int row = 0; row < rows; ++row) {
            const float polar = (static_cast<float>(row) + 0.5f) / static_cast<float>(rows) * pi; // from straight up (0) to straight down (pi)
            const float solidAngle = (pi / static_cast<float>(rows)) * (2.0f * pi / static_cast<float>(columns)) * std::sin(polar);
            for (int column = 0; column < columns; ++column) {
                const float azimuth = (static_cast<float>(column) + 0.5f) / static_cast<float>(columns) * 2.0f * pi;
                const Vec3 direction{std::sin(polar) * std::cos(azimuth), std::cos(polar), std::sin(polar) * std::sin(azimuth)};
                const Vec3 light = radiance(direction);
                const std::array<float, 9> basis = shBasis(direction);
                for (size_t i = 0; i < 9; ++i) result.terms[i] = result.terms[i] + light * (basis[i] * solidAngle);
            }
        }
        // What a surface collects is the sky weighted by the cosine of the angle to its normal, divided by pi to make a number to multiply the colour
        // by. In the basis that is a factor for each band: pi, 2 pi / 3 and pi / 4 (then divided by pi).
        const float band[9] = {1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f};
        for (size_t i = 0; i < 9; ++i) result.terms[i] = result.terms[i] * band[i];
        LENS_LOG_END(debug, "projectSky");
        return result;
    }

} // Lens::Internal
