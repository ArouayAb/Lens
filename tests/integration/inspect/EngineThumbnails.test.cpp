// Integration: the frame thumbnails of a real renderer on the GPU (skipped where there is none), read by the analysis of the inspection server: a lamp that turns on at a known frame is found at that frame and in its
// cell, a smooth move of the camera is not reported, and a golden picture fails with a heatmap when a light has moved and passes when the scene is only built again.
#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <unistd.h>
#include <lens/lens.hpp>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/runtime/EngineImpl.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "engine/thumbnail/ThumbnailRing.hpp"
#include "engine/zoom/ZoomFrameAdapter.hpp"
#include "engine/zoom/ZoomThumbnailAdapter.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"
#include "zoom/server/analyze/ImageCompare.hpp"
#include "zoom/server/analyze/Thumbnails.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    constexpr uint32_t pictureWidth = 160;
    constexpr uint32_t pictureHeight = 90;
    constexpr float cameraHeight = 6.0f;

    // A floor seen from above by a camera on a rail, a dim sun, and the lamps a test adds; drawn by a renderer on the GPU into a small offscreen target, with the thumbnail on.
    struct GpuWorld {
        std::unique_ptr<Rhi::Device> device;
        std::unique_ptr<Rhi::OffscreenTarget> target;
        std::unique_ptr<AssetsImpl> assets;
        EntityTypeRegistry registry;
        std::unique_ptr<SceneImpl> scene;
        Telemetry core;
        ThumbnailRing ring;
        std::unique_ptr<Renderer> renderer;
        EntityId camera;
        uint64_t frame{0};

        explicit GpuWorld(std::unique_ptr<Rhi::Device> gpu, float sun = 0.05f) : device(std::move(gpu))
        {
            target = device->createOffscreenTarget({pictureWidth, pictureHeight});
            assets = std::make_unique<AssetsImpl>(*device);
            scene = std::make_unique<SceneImpl>(*assets, registry);
            renderer = std::make_unique<Renderer>(*device, *target, *assets);
            RenderSettings settings = renderer->settings();
            settings.toneMapper = ToneMapper::Linear;
            settings.environmentLighting = false;
            renderer->setSettings(settings);
            renderer->setTelemetry(core, ring);
            core.setMode(TelemetryMode::Watch);

            const Vec3 normal{0.0f, 1.0f, 0.0f};
            MeshData quad;
            quad.vertices = {{{-10.0f, 0.0f, 10.0f}, normal, {0.0f, 1.0f}}, {{10.0f, 0.0f, 10.0f}, normal, {1.0f, 1.0f}}, {{10.0f, 0.0f, -10.0f}, normal, {1.0f, 0.0f}}, {{-10.0f, 0.0f, -10.0f}, normal, {0.0f, 0.0f}}};
            quad.indices = {0, 1, 2, 0, 2, 3};
            scene->create("Floor").setMesh(assets->addMesh(quad));
            camera = scene->create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 60.0f});
            scene->transform(camera).position = {0.0f, cameraHeight, 0.0f};
            scene->transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, -0.001f});
            scene->setActiveCamera(camera);
            scene->create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = sun});
        }
        ~GpuWorld() { device->waitIdle(); } // the GPU may still be on the last frame

        EntityId addLamp(const Vec3& position, float intensity, float radius = 2.5f)
        {
            const EntityId lamp = scene->create("Lamp").setPointLight({.color = {1.0f, 0.8f, 0.5f}, .intensity = intensity, .radius = radius});
            scene->transform(lamp).position = position;
            return lamp;
        }

        void draw()
        {
            core.beginFrame(++frame);
            renderer->drawFrame(*scene);
            core.endFrame();
        }

        // What the analysis is given: every thumbnail the ring holds.
        [[nodiscard]] Zoom::ThumbnailSet remembered() const
        {
            ThumbnailRing::Snapshot snapshot = ring.snapshot(0, UINT64_MAX);
            Zoom::ThumbnailSet set;
            set.columns = thumbnailColumns;
            set.rows = thumbnailRows;
            set.frames = std::move(snapshot.frames);
            set.pixels = std::move(snapshot.pixels);
            return set;
        }
    };

    // The cell of the thumbnail that a point on the floor falls in, for the camera above the floor looking straight down (image up is the floor's -z, image right its +x).
    struct Cell {
        int x;
        int y;
    };
    Cell cellOfFloorPoint(float x, float z, float cameraX = 0.0f)
    {
        const float halfHeight = cameraHeight * std::tan(Angle::degrees(60.0f).radians() / 2.0f);
        const float halfWidth = halfHeight * static_cast<float>(pictureWidth) / static_cast<float>(pictureHeight);
        return {static_cast<int>((((x - cameraX) / halfWidth) + 1.0f) / 2.0f * thumbnailColumns), static_cast<int>(((z / halfHeight) + 1.0f) / 2.0f * thumbnailRows)};
    }

    // Skips the test (returns null) where there is no GPU.
    std::unique_ptr<Rhi::Device> gpuOrNull()
    {
        auto device = LensTest::makeVulkanDevice();
        if (!device) MESSAGE("No usable Vulkan GPU, test skipped");
        return device;
    }

} // namespace

TEST_CASE("a lamp that turns on at a known frame is found by analyze.temporal at that frame and in the lamp's cell")
{
    auto gpu = gpuOrNull();
    if (!gpu) return;
    GpuWorld world(std::move(gpu));
    const EntityId lamp = world.addLamp({3.0f, 0.6f, 0.0f}, 0.0f);

    constexpr uint64_t turnedOn = 40;
    for (uint64_t frame = 1; frame <= 70; ++frame) {
        if (frame == turnedOn) world.scene->setPointLight(lamp, {.color = {1.0f, 0.8f, 0.5f}, .intensity = 40.0f, .radius = 2.5f});
        world.draw();
    }
    const Zoom::ThumbnailSet set = world.remembered();
    REQUIRE(set.frames.size() > 50);
    const Zoom::TemporalResult result = Zoom::analyzeTemporal(set, {thumbnailColumns, thumbnailRows}, 0.05);

    REQUIRE(result.frames.size() == 1);
    CHECK(result.frames[0].frame == turnedOn);
    REQUIRE_FALSE(result.cells.empty());
    for (const Zoom::CellChange& cell : result.cells) CHECK(cell.jumps == std::vector<uint64_t>{turnedOn}); // every cell that changed did so in that frame, and only then

    // The pool of light is round and many cells wide (and white at its middle, where nothing more can change): where the frames before and after differ, it is centred on the lamp's cell.
    const Zoom::ThumbnailSet around = world.ring.snapshot(turnedOn - 1, turnedOn).frames.size() == 2 ? [&] {
        ThumbnailRing::Snapshot two = world.ring.snapshot(turnedOn - 1, turnedOn);
        Zoom::ThumbnailSet pair;
        pair.columns = thumbnailColumns;
        pair.rows = thumbnailRows;
        pair.frames = std::move(two.frames);
        pair.pixels = std::move(two.pixels);
        return pair;
    }() : Zoom::ThumbnailSet{};
    REQUIRE(around.frames.size() == 2);
    const Zoom::DiffResult diff = Zoom::diffGrids(around.grid(0), around.grid(1), thumbnailColumns, thumbnailRows, {thumbnailColumns, thumbnailRows}, thumbnailColumns * thumbnailRows);
    double weight = 0.0;
    double centreX = 0.0;
    double centreY = 0.0;
    for (const Zoom::RegionDifference& region : diff.regions) {
        weight += region.lumaChange;
        centreX += region.lumaChange * (region.x + 0.5);
        centreY += region.lumaChange * (region.y + 0.5);
    }
    REQUIRE(weight > 0.0);
    const Cell wanted = cellOfFloorPoint(3.0f, 0.0f);
    CHECK(std::abs(centreX / weight - wanted.x) < 2.0);
    CHECK(std::abs(centreY / weight - wanted.y) < 2.0);
}

TEST_CASE("a smooth move of the camera over lit ground reports no jump above the threshold")
{
    auto gpu = gpuOrNull();
    if (!gpu) return;
    GpuWorld world(std::move(gpu));
    for (const float x : {-6.0f, -2.0f, 2.0f, 6.0f}) world.addLamp({x, 0.6f, x * 0.3f}, 40.0f);

    for (uint64_t frame = 1; frame <= 70; ++frame) {
        world.scene->transform(world.camera).position = {-2.0f + 0.04f * static_cast<float>(frame), cameraHeight, 0.0f}; // 4 cm a frame
        world.draw();
    }
    const Zoom::ThumbnailSet set = world.remembered();
    REQUIRE(set.frames.size() > 50);
    const Zoom::TemporalResult result = Zoom::analyzeTemporal(set, {thumbnailColumns, thumbnailRows}, 0.05);
    CHECK(result.cells.empty());
    CHECK(result.frames.empty());
    // The move is really seen: the picture does change from frame to frame, only never by much in one cell.
    const Zoom::TemporalResult watching = Zoom::analyzeTemporal(set, {thumbnailColumns, thumbnailRows}, 0.0);
    CHECK(watching.cellsOver > 100);
}

TEST_CASE("the same scene built again passes a golden compare, and a light that moved fails it with a heatmap that shows where")
{
    auto gpu = gpuOrNull();
    if (!gpu) return;
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("lens-golden-" + std::to_string(::getpid()));
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{folder};

    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Vulkan;
    config.clock.fixed = true;
    config.settings.graphics.toneMapper = ToneMapper::Linear;
    config.settings.graphics.shadows = ShadowQuality::Off;
    config.settings.graphics.environment = false;
    const auto build = [&](float lampX) {
        Ptr<Engine> engine(createEngine(config));
        Scene& scene = engine->scene();
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData quad;
        quad.vertices = {{{-10.0f, 0.0f, 10.0f}, normal, {0.0f, 1.0f}}, {{10.0f, 0.0f, 10.0f}, normal, {1.0f, 1.0f}}, {{10.0f, 0.0f, -10.0f}, normal, {1.0f, 0.0f}}, {{-10.0f, 0.0f, -10.0f}, normal, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(quad));
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 60.0f});
        scene.transform(camera).position = {0.0f, cameraHeight, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, -0.001f});
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.05f});
        const EntityId lamp = scene.create("Lamp").setPointLight({.color = {1.0f, 0.8f, 0.5f}, .intensity = 40.0f, .radius = 2.5f});
        scene.transform(lamp).position = {lampX, 0.6f, 0.0f};
        return engine->renderToImage({static_cast<int>(pictureWidth), static_cast<int>(pictureHeight)});
    };
    const auto asImage = [](const std::vector<uint8_t>& pixels) { return Zoom::Image{pictureWidth, pictureHeight, pixels}; };

    const std::vector<uint8_t> first = build(1.0f);
    if (first.empty()) {
        MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
        return;
    }
    // Store it the way assert.record does, and read it back the way assert.image does (an engine that draws nothing hosts the adapter: only its folder of goldens is used).
    EngineConfig hostConfig;
    hostConfig.headless = true;
    hostConfig.device.backend = Backend::Null;
    EngineImpl host(hostConfig);
    ZoomFrameAdapter goldens(host, nullptr, folder);
    goldens.saveGolden("lamp", asImage(first));
    const std::optional<Zoom::Image> golden = goldens.loadGolden("lamp");
    REQUIRE(golden.has_value());

    const Zoom::CompareResult rebuilt = Zoom::compareImages(asImage(build(1.0f)), *golden, {}, true);
    CHECK(rebuilt.same);
    CHECK(rebuilt.differing == 0);

    const Zoom::CompareResult moved = Zoom::compareImages(asImage(build(1.6f)), *golden, {2, 20}, true);
    CHECK_FALSE(moved.same);
    CHECK(moved.differing > 100);
    REQUIRE(moved.heatmap.rgba.size() == golden->rgba.size());
    // The heat is the edge of the pool of light, which moved: its middle between where the lamp was and where it is now. A corner far from the lamp is only the dim copy of the picture.
    double heat = 0.0;
    double sumX = 0.0;
    double sumY = 0.0;
    for (uint32_t y = 0; y < pictureHeight; ++y) {
        for (uint32_t x = 0; x < pictureWidth; ++x) {
            const size_t at = (static_cast<size_t>(y) * pictureWidth + x) * 4;
            if (moved.heatmap.rgba[at + 1] != 0 || moved.heatmap.rgba[at + 2] != 0) continue; // the pixels that are the same are grey; the ones that differ are pure red
            heat += 1.0;
            sumX += x;
            sumY += y;
        }
    }
    REQUIRE(heat > 100.0);
    const Cell before = cellOfFloorPoint(1.0f, 0.0f);
    const Cell after = cellOfFloorPoint(1.6f, 0.0f);
    const double pixelsPerCell = static_cast<double>(pictureWidth) / thumbnailColumns;
    CHECK(std::abs(sumX / heat - (before.x + after.x + 1) / 2.0 * pixelsPerCell) < 3.0 * pixelsPerCell);
    CHECK(std::abs(sumY / heat - (before.y + 0.5) * pictureHeight / thumbnailRows) < 3.0 * pixelsPerCell);
    CHECK(moved.heatmap.rgba[(2 * pictureWidth + 2) * 4] < 64);
}
