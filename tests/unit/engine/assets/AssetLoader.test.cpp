// Tests of AssetLoader: loads that run in the background, read by a worker (or by the engine's thread when there is none) and made a little at a time.
#include <doctest/doctest.h>

#include <chrono>
#include <lens/Api.hpp>
#include <thread>
#include "engine/assets/AssetLoader.hpp"
#include "engine/assets/AssetsImpl.hpp"
#include "rhi/null/NullDevice.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // A device and assets with a loader that has `workers` threads; update() with a big budget until everything is done.
    struct Fixture {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};

        explicit Fixture(int workers = 0) { assets.setLoadWorkers(workers); }

        // Keeps calling update (the engine does once a frame) until nothing is pending, for at most a few seconds. False when it never finished.
        bool finish(double budget = 1000.0)
        {
            const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (assets.pendingLoads() > 0) {
                assets.updateLoads(budget);
                if (std::chrono::steady_clock::now() > limit) return false;
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
            return true;
        }
    };

    std::filesystem::path writeSky()
    {
        std::string file = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n";
        for (int i = 0; i < 8; ++i) {
            file += static_cast<char>(100);
            file += static_cast<char>(120);
            file += static_cast<char>(140);
            file += static_cast<char>(129);
        }
        return writeTempFile("lens-test-loader-sky.hdr", file);
    }

} // namespace

TEST_CASE("a texture loaded in the background is pending until the engine's thread makes it, and then it can be taken")
{
    Fixture f;
    const size_t texturesBefore = f.assets.textureCount();
    const LoadHandle request = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb);
    REQUIRE(request.valid());
    CHECK(f.assets.loadState(request) == LoadState::Pending);
    CHECK(f.assets.pendingLoads() == 1);
    CHECK(f.assets.textureCount() == texturesBefore); // nothing made yet

    REQUIRE(f.finish());
    CHECK(f.assets.loadState(request) == LoadState::Ready);
    CHECK(f.assets.pendingLoads() == 0);
    CHECK(f.assets.textureCount() == texturesBefore + 1);

    const TextureHandle texture = f.assets.takeTexture(request);
    CHECK(texture.valid());
    CHECK(f.assets.release(request)); // the request goes, the texture stays: it was taken
    CHECK(f.assets.textureCount() == texturesBefore + 1);
    CHECK(f.assets.release(texture));
}

TEST_CASE("a request that is released without taking its result gives the asset back, and a request that is released while it is pending leaves nothing behind")
{
    Fixture f;
    const size_t texturesBefore = f.assets.textureCount();
    const LoadHandle done = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb);
    REQUIRE(f.finish());
    REQUIRE(f.assets.textureCount() == texturesBefore + 1);
    CHECK(f.assets.release(done));
    CHECK(f.assets.textureCount() == texturesBefore); // not taken: released with the request

    const LoadHandle pending = f.assets.loadTextureAsync(checkerImage, ColorSpace::Linear);
    CHECK(f.assets.release(pending)); // before anything was decoded or made
    CHECK(f.assets.pendingLoads() == 0);
    f.assets.updateLoads(1000.0);
    CHECK(f.assets.textureCount() == texturesBefore);
    CHECK_FALSE(f.assets.release(pending)); // already gone
}

TEST_CASE("a file that cannot be read makes a request that fails with a message that names the file")
{
    Fixture f;
    const LoadHandle request = f.assets.loadTextureAsync("no_such_picture.png", ColorSpace::Srgb);
    REQUIRE(f.finish());
    CHECK(f.assets.loadState(request) == LoadState::Failed);
    CHECK(std::string(f.assets.loadError(request)).find("no_such_picture.png") != std::string::npos);
    CHECK_FALSE(f.assets.takeTexture(request).valid());
    CHECK(f.assets.release(request));

    const LoadHandle model = f.assets.loadModelAsync("no_such_model.glb");
    REQUIRE(f.finish());
    CHECK(f.assets.loadState(model) == LoadState::Failed);
    const LoadHandle sky = f.assets.loadEnvironmentAsync("no_such_sky.hdr");
    REQUIRE(f.finish());
    CHECK(f.assets.loadState(sky) == LoadState::Failed);
}

TEST_CASE("a handle that finds no request says Failed, and nothing can be taken from a request of another kind, twice, or before it is ready")
{
    Fixture f;
    CHECK(f.assets.loadState(LoadHandle{}) == LoadState::Failed);
    CHECK(std::string(f.assets.loadError(LoadHandle{})).empty());
    CHECK_FALSE(f.assets.release(LoadHandle{}));

    const LoadHandle request = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb);
    CHECK_FALSE(f.assets.takeTexture(request).valid()); // not ready
    CHECK(std::string(lastError()).find("not finished") != std::string::npos);
    REQUIRE(f.finish());
    CHECK_FALSE(f.assets.takeModel(request).valid()); // a texture request
    CHECK(std::string(lastError()).find("another kind") != std::string::npos);
    CHECK(f.assets.takeTexture(request).valid());
    CHECK_FALSE(f.assets.takeTexture(request).valid()); // taken
    CHECK(std::string(lastError()).find("taken already") != std::string::npos);
}

TEST_CASE("requests are made in the order they were asked for, and the budget lets one through at least, then stops")
{
    Fixture f;
    const LoadHandle first = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb);
    const LoadHandle second = f.assets.loadTextureAsync(checkerImage, ColorSpace::Linear);
    const LoadHandle third = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb, nullptr, TextureOptions{.mipmaps = false});
    // A budget of nothing: one request a frame, the oldest first.
    CHECK(f.assets.updateLoads(0.0) == 1);
    CHECK(f.assets.loadState(first) == LoadState::Ready);
    CHECK(f.assets.loadState(second) == LoadState::Pending);
    CHECK(f.assets.updateLoads(0.0) == 1);
    CHECK(f.assets.loadState(second) == LoadState::Ready);
    CHECK(f.assets.loadState(third) == LoadState::Pending);
    CHECK(f.assets.updateLoads(0.0) == 1);
    CHECK(f.assets.loadState(third) == LoadState::Ready);
    CHECK(f.assets.updateLoads(0.0) == 0); // nothing left
}

TEST_CASE("a file that is loaded already is ready at once, with one more reference, and loads once however many ask")
{
    Fixture f;
    const TextureHandle loaded = f.assets.loadTexture(checkerImage, ColorSpace::Srgb);
    REQUIRE(loaded.valid());
    const size_t textures = f.assets.textureCount();
    const LoadHandle request = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb);
    CHECK(f.assets.loadState(request) == LoadState::Ready);
    CHECK(f.assets.pendingLoads() == 0);
    const TextureHandle again = f.assets.takeTexture(request);
    CHECK(again == loaded);
    CHECK(f.assets.textureCount() == textures);
    CHECK(f.assets.release(again));
    CHECK(f.assets.release(loaded)); // two references, two releases
    CHECK(f.assets.textureCount() == textures - 1);

    // Two requests for the same new file: the second finds the first's asset when its turn comes, and there is one texture.
    const LoadHandle a = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb);
    const LoadHandle b = f.assets.loadTextureAsync(checkerImage, ColorSpace::Srgb);
    REQUIRE(f.finish());
    CHECK(f.assets.takeTexture(a) == f.assets.takeTexture(b));
    CHECK(f.assets.textureCount() == textures);
}

TEST_CASE("a model and an environment load in the background too, and the model is the one loadModel makes")
{
    Fixture f;
    const LoadHandle model = f.assets.loadModelAsync(sampleModel);
    const std::filesystem::path sky = writeSky();
    const LoadHandle environment = f.assets.loadEnvironmentAsync(sky.string().c_str(), 1.0f);
    CHECK(f.assets.pendingLoads() == 2);
    REQUIRE(f.finish());
    REQUIRE(f.assets.loadState(model) == LoadState::Ready);
    REQUIRE(f.assets.loadState(environment) == LoadState::Ready);

    const ModelHandle handle = f.assets.takeModel(model);
    REQUIRE(handle.valid());
    CHECK(f.assets.modelPartCount(handle) == 2);
    CHECK(f.assets.loadModel(sampleModel) == handle); // the same file: the same model
    CHECK(f.assets.takeEnvironment(environment).valid());
    CHECK(f.assets.environmentCount() == 1);
    std::filesystem::remove(sky);
}

TEST_CASE("with workers the decoding is done on other threads and the engine's thread only makes the assets")
{
    Fixture f(3);
    std::vector<LoadHandle> requests;
    for (int i = 0; i < 12; ++i) requests.push_back(f.assets.loadTextureAsync(checkerImage, i % 2 == 0 ? ColorSpace::Srgb : ColorSpace::Linear, nullptr, TextureOptions{.mipmaps = i < 6}));
    REQUIRE(f.finish());
    for (const LoadHandle request : requests) CHECK(f.assets.loadState(request) == LoadState::Ready);
    CHECK(f.assets.textureCount() >= 4);
}

TEST_CASE("destroying the assets while workers still decode is not a problem")
{
    for (int round = 0; round < 5; ++round) {
        Fixture f(2);
        for (int i = 0; i < 20; ++i) static_cast<void>(f.assets.loadModelAsync(sampleModel));
    }
}
