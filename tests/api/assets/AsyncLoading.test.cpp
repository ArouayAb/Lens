// Tests of the public API: loading in the background. The game goes on while the file is read; the asset appears when the request is Ready, and is the same as one loaded the usual way.
#include <doctest/doctest.h>

#include <chrono>
#include <thread>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    // Runs frames (the engine makes what the workers decoded inside them) until the request is done: false if it never is.
    bool runUntilDone(Engine& engine, LoadHandle request, int* frames = nullptr)
    {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        int count = 0;
        while (engine.assets().loadState(request) == LoadState::Pending) {
            if (std::chrono::steady_clock::now() > limit || !engine.beginFrame()) return false;
            engine.endFrame();
            ++count;
            std::this_thread::sleep_for(std::chrono::microseconds(300));
        }
        if (frames != nullptr) *frames = count;
        return true;
    }

    Ptr<Engine> engineWithThreads(int threads)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.clock.fixed = true;
        config.settings.performance.threads = threads;
        return Engine::create(config);
    }

} // namespace

TEST_CASE("a model asked for in the background arrives while the frames go on, and is placed like any other")
{
    for (const int threads : {1, 0}) { // the engine's thread alone, and the engine's choice (workers)
        auto engine = engineWithThreads(threads);
        Assets& assets = engine->assets();
        const LoadHandle request = assets.loadModelAsync(sampleModel);
        REQUIRE(request.valid());
        CHECK(assets.loadState(request) == LoadState::Pending);
        CHECK(assets.pendingLoads() == 1);
        REQUIRE(runUntilDone(*engine, request));
        REQUIRE(assets.loadState(request) == LoadState::Ready);
        CHECK(assets.pendingLoads() == 0);

        const ModelHandle model = assets.takeModel(request);
        REQUIRE(model.valid());
        CHECK(assets.release(request));
        CHECK(!engine->scene().instantiate(engine->assets(), model).empty());
        CHECK(assets.loadModel(sampleModel) == model); // the same model, as when it is loaded the usual way
        CHECK(assets.release(model));
        CHECK(assets.release(model));
    }
}

TEST_CASE("a request that fails says so with the name of the file, and the engine goes on")
{
    auto engine = engineWithThreads(0);
    const LoadHandle request = engine->assets().loadTextureAsync("nothing_here.png", ColorSpace::Srgb);
    REQUIRE(runUntilDone(*engine, request));
    CHECK(engine->assets().loadState(request) == LoadState::Failed);
    CHECK(std::string(engine->assets().loadError(request)).find("nothing_here.png") != std::string::npos);
    CHECK(engine->assets().release(request));
    REQUIRE(engine->beginFrame()); // still running
    engine->endFrame();
}

TEST_CASE("a model that was loaded in the background gives the same picture as one loaded the usual way")
{
    const auto render = [](bool background) -> std::vector<uint8_t> {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.msaa = 1;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        ModelHandle model;
        if (background) {
            const LoadHandle request = engine->assets().loadModelAsync(sampleModel);
            if (!runUntilDone(*engine, request)) return {};
            model = engine->assets().takeModel(request);
            engine->assets().release(request);
        } else {
            model = engine->assets().loadModel(sampleModel);
        }
        Scene& scene = engine->scene();
        scene.instantiate(engine->assets(), model);
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(50.0f), .nearPlane = 0.1f, .farPlane = 50.0f});
        scene.transform(camera).position = {0.0f, 1.0f, 5.0f};
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {-0.4f, -1.0f, -0.3f}, .intensity = 2.0f});
        return engine->renderToImage({96, 64});
    };
    const std::vector<uint8_t> usual = render(false);
    const std::vector<uint8_t> background = render(true);
    if (usual.empty() || background.empty()) return; // no GPU
    REQUIRE(usual.size() == background.size());
    size_t differing = 0;
    size_t lit = 0;
    for (size_t i = 0; i < usual.size(); ++i) differing += usual[i] != background[i] ? 1 : 0;
    for (size_t i = 0; i + 3 < usual.size(); i += 4) lit += (usual[i] + usual[i + 1] + usual[i + 2]) > 60 ? 1 : 0;
    CHECK(differing == 0);
    CHECK(lit > 96u * 64u / 50u); // something was drawn, so that "the same" means something
}

TEST_CASE("several requests for one file with different options all finish, and each is released on its own")
{
    auto engine = engineWithThreads(1);
    std::vector<LoadHandle> requests;
    for (int i = 0; i < 6; ++i) requests.push_back(engine->assets().loadTextureAsync(checkerImage, i % 2 == 0 ? ColorSpace::Srgb : ColorSpace::Linear, nullptr, TextureOptions{.mipmaps = i < 3, .anisotropy = static_cast<float>(1 + i)}));
    int frames = 0;
    for (const LoadHandle request : requests) REQUIRE(runUntilDone(*engine, request, &frames));
    for (const LoadHandle request : requests) {
        CHECK(engine->assets().loadState(request) == LoadState::Ready);
        CHECK(engine->assets().release(request));
    }
    CHECK(engine->assets().pendingLoads() == 0);
}
