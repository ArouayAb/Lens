// Tests of the public API: Stats. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <chrono>
#include <thread>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("the statistics follow the frames")
{
    auto engine = makeNullEngine();
    engine->scene().create("A");
    engine->scene().create("B");

    for (int i = 0; i < 4; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        REQUIRE(engine->beginFrame());
        engine->endFrame();
    }

    const EngineStats& stats = engine->stats();
    CHECK(stats.frame == 4);
    CHECK(stats.entities == 2);
    CHECK(stats.materials >= 2);                  // the engine's own white and checker materials
    CHECK(stats.meshes >= 1);                     // the cube
    CHECK(stats.frameTime.latest >= 4.0);         // each frame waited at least 5 ms
    CHECK(stats.frameTime.average >= 4.0);
    CHECK(stats.frameTime.maximum >= stats.frameTime.minimum);
    CHECK(stats.fps > 0.0);
    CHECK(stats.memory.process > 0);
    CHECK(stats.memory.textureBytes > 0);
    CHECK(stats.memory.meshBytes > 0);
    CHECK(stats.memory.gpuUsed > 0); // measured about once a second, so it may lag behind the asset numbers
}

TEST_CASE("statistics grow with what is loaded")
{
    auto engine = makeNullEngine();
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    const uint64_t texturesBefore = engine->stats().memory.textureBytes;
    const uint64_t meshesBefore = engine->stats().memory.meshBytes;

    REQUIRE(engine->assets().loadModel(sampleModel).valid());
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->stats().memory.textureBytes > texturesBefore);
    CHECK(engine->stats().memory.meshBytes > meshesBefore);
}

TEST_CASE("statistics can be turned off")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.developer.collectStats = false;
    auto engine = Engine::create(config);

    for (int i = 0; i < 3; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        REQUIRE(engine->beginFrame());
        engine->endFrame();
    }
    CHECK(engine->stats().frame == 3);           // counting frames is free
    CHECK(engine->stats().frameTime.latest == 0.0);
    CHECK(engine->stats().memory.process == 0);
}

TEST_CASE("the overlay is drawn over the picture on a real GPU")
{
    const auto render = [](bool overlay) -> std::vector<uint8_t> {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.clock.fixed = true;
        config.settings.developer.enabled = overlay; // the overlay is shown while the developer tools are on
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        engine->scene().loadFile(demoScene);
        for (int frame = 0; frame < 5; ++frame) {
            REQUIRE(engine->beginFrame());
            engine->endFrame();
        }
        return engine->renderToImage({640, 360});
    };

    const auto without = render(false);
    if (without.empty()) return;
    const auto with = render(true);
    REQUIRE(with.size() == without.size());

    // The overlay's panel is in the top left corner: some pixels there differ, the bottom right corner does not.
    int differentInPanel = 0;
    for (int y = 10; y < 100; ++y) {
        for (int x = 10; x < 200; ++x) {
            const size_t offset = (static_cast<size_t>(y) * 640 + static_cast<size_t>(x)) * 4;
            if (with[offset] != without[offset] || with[offset + 1] != without[offset + 1] || with[offset + 2] != without[offset + 2]) ++differentInPanel;
        }
    }
    CHECK(differentInPanel > 1000);

    int differentElsewhere = 0;
    for (int y = 250; y < 350; ++y) {
        for (int x = 400; x < 630; ++x) {
            const size_t offset = (static_cast<size_t>(y) * 640 + static_cast<size_t>(x)) * 4;
            if (with[offset] != without[offset] || with[offset + 1] != without[offset + 1] || with[offset + 2] != without[offset + 2]) ++differentElsewhere;
        }
    }
    CHECK(differentElsewhere == 0);
}

TEST_CASE("the overlay text is the same size in pictures of every size")
{
    // A picture without a window has a pixel density of 1, so the overlay is 12 pixels high however big the picture is.
    // The panel (a dark rectangle in the top left corner) is therefore the same number of pixels in a small and in a big picture.
    const auto panelWidth = [](int width, int height) -> int {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.clock.fixed = true;
        config.settings.developer.enabled = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return -1;
        }
        Ptr<Engine> engine(raw);
        for (int frame = 0; frame < 3; ++frame) {
            REQUIRE(engine->beginFrame());
            engine->endFrame();
        }
        const std::vector<uint8_t> image = engine->renderToImage({width, height});
        // Along the row 40 pixels from the top, count the pixels from the left edge until the panel ends: it is dark, the clear
        // colour of the background is a little bluer. Use the first pixel that is back to the background colour.
        const size_t rowStart = static_cast<size_t>(40) * static_cast<size_t>(width) * 4;
        int last = 0;
        for (int x = 0; x < width; ++x) {
            const size_t offset = rowStart + static_cast<size_t>(x) * 4;
            if (image[offset + 2] < 50) last = x; // panel pixels have a blue of about 36; the clear colour has about 63
        }
        return last;
    };

    const int small = panelWidth(640, 360);
    if (small < 0) return;
    const int big = panelWidth(1920, 1080);
    CHECK(small > 100);
    CHECK(big == small); // exactly the same: the picture is three times as large, the overlay is not
}

TEST_CASE("the statistics count the rigid bodies, the awake ones, and the steps the frame ran")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.physics.stepsPerSecond = 100; // a step is 10 ms
    auto engine = Engine::create(config);
    Scene& scene = engine->scene();
    scene.create("Floor").setCollider({.shape = ColliderShape::Box, .size = {20, 0.5f, 20}}).setRigidBody({.type = BodyType::Static});
    scene.create("Crate").setCollider({.shape = ColliderShape::Box, .size = {0.5f, 0.5f, 0.5f}}).setRigidBody({.type = BodyType::Dynamic}).transform().position = {0, 5, 0};

    REQUIRE(engine->beginFrame()); // no time behind the first frame: no step
    engine->endFrame();
    CHECK(engine->stats().physics.steps == 0);
    CHECK(engine->stats().physics.stepMs == 0.0);

    std::this_thread::sleep_for(std::chrono::milliseconds(35));
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    const PhysicsStats& physics = engine->stats().physics;
    CHECK(physics.steps >= 3);
    CHECK(physics.stepMs > 0.0);
    CHECK(physics.bodies == 2);
    CHECK(physics.awakeBodies == 1); // the floor never wakes
}

TEST_CASE("the statistics say whether this build counts allocations, and if it does, a frame that makes entities allocated")
{
    auto engine = makeNullEngine();
    REQUIRE(engine->beginFrame());
    for (int i = 0; i < 50; ++i) engine->scene().create("Thing");
    engine->endFrame();

    const AllocationStats& allocations = engine->stats().allocations;
    if (allocations.counted) {
        CHECK(allocations.allocations > 0);
        CHECK(allocations.bytes > 0);
    } else {
        CHECK(allocations.allocations == 0); // a build that does not count has nothing to say, and says so
        CHECK(allocations.bytes == 0);
    }
}
