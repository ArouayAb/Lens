// Tests of ZoomFrameAdapter, what the capture and measure methods of the inspection server read from the engine: the reason pictures are refused, the default size, PNG encoding and the frame statistics.
// Built only with the inspection server (LENS_INSPECT).
#include <doctest/doctest.h>

#if LENS_INSPECT

#include "engine/runtime/EngineImpl.hpp"
#include "engine/zoom/ZoomFrameAdapter.hpp"
#include <unistd.h>
#include <filesystem>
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
        std::filesystem::path goldens{std::filesystem::temp_directory_path() / ("lens-goldens-" + std::to_string(::getpid()))};
        EngineImpl engine{nullEngineConfig()}; // the engine the adapter draws and reads statistics through
        ZoomFrameAdapter host{engine, nullptr, goldens};
        ~Fixture() { std::filesystem::remove_all(goldens); }
    };

    Zoom::Image smallPicture()
    {
        Zoom::Image image;
        image.width = 2;
        image.height = 2;
        for (uint8_t i = 0; i < 4; ++i) image.rgba.insert(image.rgba.end(), {static_cast<uint8_t>(i * 50), 10, 20, 255});
        return image;
    }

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

TEST_CASE("a golden that is saved is found again by its name, and a name that is not there is nothing")
{
    Fixture f;
    CHECK_FALSE(f.host.loadGolden("lights-on").has_value());
    const Zoom::Image saved = smallPicture();
    f.host.saveGolden("lights-on", saved);
    const std::optional<Zoom::Image> loaded = f.host.loadGolden("lights-on");
    REQUIRE(loaded.has_value());
    CHECK(loaded->width == 2);
    CHECK(loaded->rgba == saved.rgba);
}

TEST_CASE("a golden name that could leave the folder is refused by the adapter, for reading and for writing")
{
    Fixture f;
    for (const char* name : {"../escape", "a/b", "..", "", ".hidden", "name with space"}) {
        CAPTURE(name);
        CHECK_THROWS_AS((void)f.host.loadGolden(name), std::invalid_argument);
        CHECK_THROWS_AS(f.host.saveGolden(name, smallPicture()), std::invalid_argument);
    }
    CHECK_FALSE(std::filesystem::exists(f.goldens.parent_path() / "escape.png"));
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
