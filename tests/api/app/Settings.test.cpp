// Tests of the public API: Settings. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <filesystem>
#include <set>
#include <string>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("a headless engine reports what it supports")
{
    auto engine = makeNullEngine();
    const Capabilities& capabilities = engine->capabilities();
    CHECK(capabilities.supports(VsyncMode::On));
    CHECK_FALSE(capabilities.supports(VsyncMode::Off));        // there is no window to pace
    CHECK_FALSE(capabilities.supports(WindowMode::Windowed));  // and no window mode
    CHECK(capabilities.maxAnisotropy >= 1.0f);
}

TEST_CASE("the engine starts with the settings it was given, limited to the machine")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.graphics.anisotropy = 4.0f;
    config.settings.graphics.vsync = VsyncMode::Off;   // a headless engine cannot do this
    config.settings.developer.enabled = true;
    config.settings.developer.overlayScale = 1.5f;
    auto engine = Engine::create(config);

    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(4.0f));
    CHECK(engine->settings().graphics.vsync == VsyncMode::On); // limited
    CHECK(engine->settings().developer.enabled);
    CHECK(engine->settings().developer.overlay);               // shown by default while the developer tools are on
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.5f));
}

TEST_CASE("applying settings limits them and says so")
{
    auto engine = makeNullEngine();

    EngineSettings wanted = engine->settings();
    wanted.graphics.anisotropy = 2.0f;
    ApplyResult result = engine->applySettings(wanted);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(2.0f));

    wanted.graphics.anisotropy = 1000.0f; // more than any GPU has
    result = engine->applySettings(wanted);
    CHECK(result.applied);
    CHECK(result.adjusted);
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(engine->capabilities().maxAnisotropy));

    wanted.graphics.windowMode = WindowMode::Fullscreen; // no window
    result = engine->applySettings(wanted);
    CHECK(result.adjusted);
    CHECK(engine->settings().graphics.windowMode == WindowMode::Windowed);
}

TEST_CASE("settings are saved and loaded as a file")
{
    const auto path = (std::filesystem::temp_directory_path() / "lens_api_settings.json").string();

    EngineSettings settings;
    settings.graphics.vsync = VsyncMode::Off;
    settings.graphics.windowSize = {1600, 900};
    settings.graphics.anisotropy = 8.0f;
    settings.developer.enabled = true;
    settings.developer.overlayKey = Key::F10;
    REQUIRE(saveSettings(settings, path.c_str()));

    EngineSettings loaded;
    REQUIRE(loadSettings(path.c_str(), &loaded));
    std::filesystem::remove(path);
    CHECK(loaded.graphics.vsync == VsyncMode::Off);
    CHECK(loaded.graphics.windowSize == SizeI{1600, 900});
    CHECK(loaded.graphics.anisotropy == doctest::Approx(8.0f));
    CHECK(loaded.developer.overlayKey == Key::F10);
    CHECK(loaded.developer.enabled);

    // Loaded settings go through applySettings like any others.
    auto engine = makeNullEngine();
    CHECK(engine->applySettings(loaded).applied);
}

TEST_CASE("settings file problems are reported with a message")
{
    EngineSettings settings;
    CHECK_FALSE(loadSettings("/definitely/not/here.json", &settings));
    CHECK(std::string(lastError()).find("here.json") != std::string::npos);
    CHECK_FALSE(saveSettings(settings, "/definitely/not/a/folder/settings.json"));
    CHECK_FALSE(loadSettings(nullptr, &settings));
}

TEST_CASE("the developer tools are off by default, and the overlay key does nothing then")
{
    auto engine = makeNullEngine();
    CHECK_FALSE(engine->settings().developer.enabled);
    CHECK(engine->settings().developer.overlay); // the overlay is "on" but nothing is shown while the tools are off

    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->settings().developer.overlay); // unchanged: the key is not read while the developer tools are off
}

TEST_CASE("the overlay key toggles the overlay while the developer tools are on, and can be disabled")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.developer.enabled = true;
    auto engine = Engine::create(config);
    CHECK(engine->settings().developer.overlay);

    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK_FALSE(engine->settings().developer.overlay);

    engine->inputSink().keyEvent(Key::F3, false);
    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->settings().developer.overlay);

    // A game that wants F3 for itself gives the engine no key.
    EngineSettings settings = engine->settings();
    settings.developer.overlayKey = Key::Count;
    engine->applySettings(settings);
    engine->inputSink().keyEvent(Key::F3, false);
    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->settings().developer.overlay); // unchanged: F3 is the game's now
}

TEST_CASE("the overlay size can be set, and is limited")
{
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    CHECK(settings.developer.overlayScale == doctest::Approx(1.0f));

    settings.developer.overlayScale = 2.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(2.0f));

    settings.developer.overlayScale = 50.0f;
    CHECK(engine->applySettings(settings).adjusted);
    CHECK(engine->settings().developer.overlayScale <= 4.0f);
}

TEST_CASE("the developer tools and the overlay can be switched while the engine runs")
{
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.developer.enabled = true;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().developer.enabled);

    settings.developer.overlay = false;
    engine->applySettings(settings);
    CHECK_FALSE(engine->settings().developer.overlay);
    CHECK(engine->settings().developer.enabled); // the tools stay on, only the panel is hidden
}

TEST_CASE("the engine reports and applies anti-aliasing")
{
    auto engine = makeNullEngine();
    CHECK(engine->settings().graphics.msaa == 1);                      // off by default
    CHECK(engine->capabilities().supportsMsaa(1));
    CHECK(engine->capabilities().supportsMsaa(4));                     // the null backend supports every count

    EngineSettings settings = engine->settings();
    settings.graphics.msaa = 4;
    ApplyResult result = engine->applySettings(settings);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);
    CHECK(engine->settings().graphics.msaa == 4);

    settings.graphics.msaa = 3;                                        // not a count: the one below
    result = engine->applySettings(settings);
    CHECK(result.adjusted);
    CHECK(engine->settings().graphics.msaa == 2);

    settings.graphics.msaa = 64;                                       // more than any GPU does
    engine->applySettings(settings);
    CHECK(engine->settings().graphics.msaa == 8);
}

TEST_CASE("an engine can start with anti-aliasing and renders pictures with it")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.graphics.msaa = 4;
    auto engine = Engine::create(config);
    CHECK(engine->settings().graphics.msaa == 4);
    REQUIRE(engine->scene().loadFile(demoScene) == 5);
    CHECK(engine->renderToImage({64, 36}).size() == 64u * 36u * 4u);   // works with every count
}

TEST_CASE("anti-aliasing smooths the edges and leaves the rest of the picture alone")
{
    const auto render = [](int msaa) -> std::vector<uint8_t> {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.clock.fixed = true;
        config.settings.graphics.msaa = msaa;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        if (!engine->capabilities().supportsMsaa(4)) {
            MESSAGE("This GPU cannot anti-alias with 4 samples, test skipped");
            return {};
        }
        REQUIRE(engine->settings().graphics.msaa == msaa);
        REQUIRE(engine->scene().loadFile(demoScene) == 5);
        REQUIRE(engine->beginFrame());
        return engine->renderToImage({320, 180});
    };

    const auto plain = render(1);
    if (plain.empty()) return;
    const auto smooth = render(4);
    if (smooth.empty()) return;

    // Edges get in-between colours that the aliased picture does not have.
    const auto colours = [](const std::vector<uint8_t>& image) {
        std::set<uint32_t> distinct;
        for (size_t i = 0; i + 3 < image.size(); i += 4) distinct.insert(static_cast<uint32_t>(image[i]) << 16 | static_cast<uint32_t>(image[i + 1]) << 8 | image[i + 2]);
        return distinct.size();
    };
    MESSAGE("distinct colours: ", colours(plain), " without, ", colours(smooth), " with 4 samples");
    CHECK(colours(smooth) > colours(plain) + 20);
    CHECK(plain != smooth);

    // The sky in the corner is far from any edge: the same with and without.
    for (const size_t pixel : {size_t{0}, size_t{5 * 320 + 5}, size_t{10 * 320 + 300}}) {
        for (size_t channel = 0; channel < 3; ++channel) CHECK(plain[pixel * 4 + channel] == smooth[pixel * 4 + channel]);
    }
}

TEST_CASE("the texture mip skip is a graphics setting: none by default, limited to 0 to 3, saved and loaded")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.textureMipSkip == 0);

    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.textureMipSkip = 9;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.textureMipSkip == maximumTextureMipSkip);
    settings.graphics.textureMipSkip = -2;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.textureMipSkip == 0);
    settings.graphics.textureMipSkip = 2;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.textureMipSkip == 2);

    // It goes through the settings file like the others.
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "lens_texture_mip_skip_settings.json";
    settings.graphics.textureMipSkip = 2;
    REQUIRE(saveSettings(settings, file.string().c_str()));
    EngineSettings loaded;
    REQUIRE(loadSettings(file.string().c_str(), &loaded));
    CHECK(loaded.graphics.textureMipSkip == 2);
    std::filesystem::remove(file);
}

TEST_CASE("the level of detail error is a graphics setting: one pixel by default, limited to 0 to 16, saved and loaded")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.lodPixelError == 1.0f);

    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.lodPixelError = 100.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.lodPixelError == maximumLodPixelError);
    settings.graphics.lodPixelError = -3.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.lodPixelError == 0.0f); // off
    settings.graphics.lodPixelError = 2.5f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.lodPixelError == 2.5f);

    const std::filesystem::path file = std::filesystem::temp_directory_path() / "lens_lod_pixel_error_settings.json";
    REQUIRE(saveSettings(settings, file.string().c_str()));
    EngineSettings loaded;
    REQUIRE(loadSettings(file.string().c_str(), &loaded));
    CHECK(loaded.graphics.lodPixelError == 2.5f);
    std::filesystem::remove(file);
}
