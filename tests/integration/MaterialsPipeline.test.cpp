// Integration: materials, the scene and the renderer on the null backend: which pipelines are used, and in which order objects are drawn.
#include <doctest/doctest.h>

#include "NullWorld.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    MaterialHandle material(AssetsImpl& assets, AlphaMode mode, bool doubleSided)
    {
        MaterialDesc desc;
        desc.alphaMode = mode;
        desc.doubleSided = doubleSided;
        return assets.addMaterial(desc);
    }

    void addMesh(SceneImpl& scene, const char* name, MeshHandle mesh, MaterialHandle material)
    {
        scene.setMesh(scene.createEntity(name), mesh, material);
    }

} // namespace

TEST_CASE("every kind of material is drawn with the pipeline made for it, and only pipelines that are needed are bound")
{
    NullWorld world;
    const MaterialHandle opaque = material(world.assets, AlphaMode::Opaque, false);
    const MaterialHandle twoSided = material(world.assets, AlphaMode::Mask, true);
    const MaterialHandle glass = material(world.assets, AlphaMode::Blend, false);

    // Start from an empty scene, so the counts below are only about these objects.
    for (const EntityId entity : {world.scene.find("Spinning cube"), world.scene.find("Circling cube"), world.scene.find("Floor")}) world.scene.destroy(entity);
    addMesh(world.scene, "Opaque", world.assets.cube(), opaque);
    addMesh(world.scene, "Leaf", world.assets.cube(), twoSided);
    addMesh(world.scene, "Glass", world.assets.cube(), glass);

    const size_t pipelineBindsBefore = world.device.stats().pipelineBinds;
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 3);
    CHECK(world.device.stats().pipelineBinds - pipelineBindsBefore == 3); // three different pipelines, one bind each
}

TEST_CASE("objects that share a pipeline and a material do not rebind them")
{
    NullWorld world;
    for (const EntityId entity : {world.scene.find("Spinning cube"), world.scene.find("Circling cube"), world.scene.find("Floor")}) world.scene.destroy(entity);
    const MaterialHandle plain = material(world.assets, AlphaMode::Opaque, false);
    for (int i = 0; i < 5; ++i) addMesh(world.scene, "Box", world.assets.cube(), plain);

    const Rhi::Null::NullStats before = world.device.stats();
    world.renderer.drawFrame(world.scene);
    const Rhi::Null::NullStats after = world.device.stats();
    CHECK(after.draws - before.draws == 5);
    CHECK(after.pipelineBinds - before.pipelineBinds == 1);
    CHECK(after.bindGroupBinds - before.bindGroupBinds == 2); // the frame's group and the material's group, once each
}

TEST_CASE("a material from textures made at run time is shared with the scene's own objects")
{
    NullWorld world;
    const std::vector<uint8_t> grey(4 * 4 * 4, 128);
    MaterialDesc desc;
    desc.baseColorTexture = world.assets.addTexture(ImageData{4, 4, grey}, ColorSpace::Srgb);
    desc.normalTexture = world.assets.addTexture(ImageData{4, 4, grey}, ColorSpace::Linear);
    const MaterialHandle bumpy = world.assets.addMaterial(desc, "bumpy");
    addMesh(world.scene, "Bumpy", world.assets.cube(), bumpy);

    const Rhi::Null::NullStats before = world.device.stats();
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 4); // the demo's three and the new one
    CHECK(world.device.stats().draws - before.draws == 4);
}
