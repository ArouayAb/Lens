// Integration: the glTF importer, the scene and the renderer on the null backend.
#include <doctest/doctest.h>

#include "fixtures/NullWorld.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the renderer draws an imported model together with the demo scene")
{
    NullWorld world;
    const ModelHandle model = world.assets.loadModel(sampleModel);
    REQUIRE(model.valid());
    std::vector<EntityId> created(2);
    world.scene.instantiate(model, Transform{}, created.data(), created.size());

    world.renderer.drawFrame(world.scene);

    const Rhi::Null::NullStats stats = world.device.stats();
    CHECK(stats.draws == 5 + 1);                  // three demo objects plus the model's two parts, and the tone mapping
    CHECK(stats.indices == 3u * 36u + 36u + 18u); // cubes, the crate and the pyramid
    CHECK(stats.bindGroupBinds >= 4);
}

TEST_CASE("a model placed several times is drawn several times and uploads nothing more")
{
    NullWorld world;
    const ModelHandle model = world.assets.loadModel(sampleModel);
    REQUIRE(model.valid());
    for (int i = 0; i < 4; ++i) {
        Transform root;
        root.position = {static_cast<float>(i) * 3.0f, 0.0f, 0.0f};
        world.scene.instantiate(model, root, nullptr, 0);
    }
    const size_t buffers = world.device.stats().buffers;
    const size_t textures = world.device.stats().textures;

    // The copies are spread along a line, and the ones the camera cannot see are not drawn: this test is about what is shared between copies, not about what is in view.
    changeSettings(world.renderer, [](RenderSettings& s) { s.culling = false; });
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 3 + 4 * 2);
    CHECK(world.device.stats().buffers == buffers + 1); // the same meshes: only the scene's instance buffer is new (made by the first frame that draws)
    CHECK(world.device.stats().textures == textures); // and the same textures
}
