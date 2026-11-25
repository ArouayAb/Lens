// Tests of RenderImportedModel.
#include <doctest/doctest.h>

#include "NullWorld.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the renderer draws an imported model together with the demo scene")
{
    NullWorld world;
    const ModelHandle model = world.assets.loadModel(sampleModel);
    REQUIRE(model.valid());
    std::vector<Entity> created(2);
    world.scene.instantiate(model, Transform{}, created.data(), created.size());

    world.renderer.drawFrame(world.scene);

    const Rhi::Null::NullStats stats = world.device.stats();
    CHECK(stats.draws == 5);                      // three demo objects plus the model's two parts
    CHECK(stats.indices == 3u * 36u + 36u + 18u); // cubes, the crate and the pyramid
    CHECK(stats.bindGroupBinds >= 4);
}
