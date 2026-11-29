// Tests of ZoomFrameAdapter, what the capture and measure methods of the inspection server read from the engine: the reason pictures are refused, the default size, PNG encoding and the frame statistics.
// Built only with the inspection server (LENS_INSPECT).
#include <doctest/doctest.h>

#if LENS_INSPECT

#include "engine/runtime/EngineImpl.hpp"
#include "engine/zoom/ZoomFrameAdapter.hpp"
#include "platform/files/ImageIO.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    EngineConfig nullEngineConfig()
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        return config;
    }

    struct Fixture {
        EngineImpl engine{nullEngineConfig()}; // the engine the adapter draws and reads statistics through
        ZoomFrameAdapter host{engine, nullptr};
    };

} // namespace

TEST_CASE("on the null backend pictures are refused with the reason, and the default size is a fixed one without a window")
{
    Fixture f;
    CHECK(f.host.unsupportedReason().find("null backend") != std::string::npos);
    const Zoom::Size size = f.host.defaultSize();
    CHECK((size.width == 1280 && size.height == 720));
}

TEST_CASE("a picture is encoded as a PNG that decodes to the same pixels")
{
    Fixture f;
    Zoom::Image image;
    image.width = 3;
    image.height = 2;
    for (uint32_t i = 0; i < 6; ++i) {
        image.rgba.push_back(static_cast<uint8_t>(i * 40));
        image.rgba.push_back(static_cast<uint8_t>(255 - i * 40));
        image.rgba.push_back(static_cast<uint8_t>(i));
        image.rgba.push_back(255);
    }
    const std::vector<uint8_t> png = f.host.encodePng(image);
    REQUIRE(png.size() > 8);
    CHECK(std::string(png.begin() + 1, png.begin() + 4) == "PNG");
    const ImageData decoded = loadImageFromMemory(png);
    CHECK(decoded.width == 3);
    CHECK(decoded.height == 2);
    CHECK(decoded.pixels == image.rgba);
}

TEST_CASE("the frame statistics say the numbers of the engine's last frame, by name")
{
    Fixture f;
    const nlohmann::json stats = f.host.frameStats();
    for (const char* key : {"frames", "fps", "frameMs", "stagesMs", "gpuPasses", "drawCalls", "triangles", "passes", "entities", "memory", "physics", "cpuLoad"}) CHECK_MESSAGE(stats.contains(key), key);
    CHECK(stats["frameMs"].contains("onePercentLow"));
    CHECK(stats["memory"].contains("gpuUsed"));
}

#endif // LENS_INSPECT
