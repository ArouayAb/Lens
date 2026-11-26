#include "engine/Environment.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "engine/SkyModel.hpp"

namespace Lens::Internal {

    namespace {

        // The light of a picture of the whole sky in a direction: the pixel that direction points at (the picture is longitude across and latitude
        // down, with the middle of the picture towards -z... as the shader reads it: see envequirect.frag).
        Vec3 pictureRadiance(const HdrImage& image, float intensity, const Vec3& direction)
        {
            LENS_LOG_BEGIN(trace, "pictureRadiance", image, intensity, direction);
            constexpr float pi = 3.14159265358979f;
            const float longitude = std::atan2(direction.z, direction.x);
            const float latitude = std::asin(std::clamp(direction.y, -1.0f, 1.0f));
            const float u = 0.5f + longitude / (2.0f * pi);
            const float v = 0.5f - latitude / pi;
            const auto x = std::min(static_cast<uint32_t>(u * static_cast<float>(image.width)), image.width - 1);
            const auto y = std::min(static_cast<uint32_t>(v * static_cast<float>(image.height)), image.height - 1);
            const size_t at = (static_cast<size_t>(y) * image.width + x) * 3;
            LENS_RETURN(trace, "pictureRadiance", Vec3(image.rgb[at], image.rgb[at + 1], image.rgb[at + 2]) * intensity);
        }

    } // namespace

    void Environment::makeCubes()
    {
        LENS_LOG_BEGIN(debug, "Environment::makeCubes");
        Rhi::RenderTextureDesc desc;
        desc.cube = true;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.extent = {environmentSkySize, environmentSkySize};
        skyCube_ = device_.createRenderTexture(desc);
        desc.extent = {environmentSpecularSize, environmentSpecularSize};
        desc.mipLevels = environmentSpecularLevels;
        specularCube_ = device_.createRenderTexture(desc);
        // Rgba16Float: 8 bytes a pixel, six faces; the blurred cube has its levels.
        uint64_t specular = 0;
        for (uint32_t level = 0; level < environmentSpecularLevels; ++level) {
            const uint64_t side = std::max(1u, environmentSpecularSize >> level);
            specular += side * side;
        }
        bytes_ += 8ull * 6ull * (static_cast<uint64_t>(environmentSkySize) * environmentSkySize + specular);
        LENS_LOG_END(debug, "Environment::makeCubes");
    }

    Environment::Environment(Rhi::Device& device, const SkyDesc& sky, std::string name) :
        device_(device), name_(std::move(name)), sky_(sky), intensity_(sky.intensity)
    {
        LENS_LOG_BEGIN(info, "Environment::Environment", device, sky, name);
        sh_ = projectSky([&](const Vec3& direction) { return skyRadiance(sky, direction); });
        makeCubes();
        LENS_LOG_END(info, "Environment::Environment");
    }

    Environment::Environment(Rhi::Device& device, const HdrImage& image, float intensity, std::string name) :
        device_(device), name_(std::move(name)), intensity_(intensity)
    {
        LENS_LOG_BEGIN(info, "Environment::Environment", device, image, intensity, name);
        if (image.width == 0 || image.height == 0 || image.rgb.size() != static_cast<size_t>(image.width) * image.height * 3) {
            throw std::invalid_argument("An environment picture needs a size and three numbers a pixel");
        }
        sh_ = projectSky([&](const Vec3& direction) { return pictureRadiance(image, intensity, direction); });

        // The picture goes to the GPU as it is kept in the file: four bytes a pixel (RGBE), read without blending (the colours are not numbers that
        // may be averaged until the shader has turned them back into light).
        const std::vector<uint8_t> bytes = encodeRgbe(image);
        Rhi::TextureDesc desc{image.width, image.height, Rhi::Format::Rgba8Unorm, 1, {}};
        desc.sampler.filter = Rhi::FilterMode::Nearest;
        desc.sampler.mipFilter = Rhi::FilterMode::Nearest;
        desc.sampler.wrapU = Rhi::WrapMode::Repeat;
        desc.sampler.wrapV = Rhi::WrapMode::ClampToEdge;
        equirect_ = device.createTexture(desc, bytes.data());
        bytes_ += static_cast<uint64_t>(image.width) * image.height * 4;
        makeCubes();
        LENS_LOG_END(info, "Environment::Environment");
    }

} // Lens::Internal
