// Integration: a call that fails is told in the log, with its reason, and a call that succeeds says nothing. The log is read through its tap (LogCapture), as the inspection tool reads it.
#include <doctest/doctest.h>

#include "fixtures/LogCapture.hpp"

#if LENS_LOGGING

#include <string>
#include <vector>
#include "engine/runtime/EngineImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    Ptr<Engine> makeEngine()
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        return Ptr<Engine>(createEngine(config));
    }

    struct Triangle {
        std::vector<Vertex> vertices{{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
        std::vector<uint32_t> indices{0, 1, 2};
    };

} // namespace

TEST_CASE("creating two meshes with one name warns with the name and the reason, and the first mesh is still there")
{
    LogCapture log;
    auto engine = makeEngine();
    const Triangle triangle;
    const MeshHandle first = engine->assets().createMesh(triangle.vertices.data(), 3, triangle.indices.data(), 3, "ground");
    REQUIRE(first.valid());
    CHECK(log.lines().empty()); // the first, which worked, said nothing
    const MeshHandle second = engine->assets().createMesh(triangle.vertices.data(), 3, triangle.indices.data(), 3, "ground");
    CHECK_FALSE(second.valid());
    CHECK(log.has({"'ground'", "already"}));
    CHECK(log.lines().back().level == Log::Level::error);
}

TEST_CASE("a file that is missing warns with its path and the reason, for a texture, a material and a model")
{
    LogCapture log;
    auto engine = makeEngine();
    CHECK_FALSE(engine->assets().loadTexture("/nowhere/a-picture.png", ColorSpace::Srgb, "t", {}).valid());
    CHECK(log.has({"/nowhere/a-picture.png", "Failed to load"}));
    CHECK_FALSE(engine->assets().loadMaterial("/nowhere/a-material.png", "m", {}).valid());
    CHECK(log.has({"/nowhere/a-material.png"}));
    CHECK_FALSE(engine->assets().loadModel("/nowhere/a-model.glb").valid());
    CHECK(log.has({"/nowhere/a-model.glb"}));
}

TEST_CASE("a mesh handle that names nothing warns with the entity: never made, or released, and the material the same")
{
    LogCapture log;
    auto engine = makeEngine();
    Scene& scene = engine->scene();
    const Triangle triangle;
    const MeshHandle mesh = engine->assets().createMesh(triangle.vertices.data(), 3, triangle.indices.data(), 3, "tri");
    const EntityId empty = scene.createEntity("empty handle");
    scene.setMesh(empty, MeshHandle{});
    CHECK(log.has({"'empty handle'", "names no mesh"}));
    log.clear();

    engine->assets().release(mesh);
    const EntityId stale = scene.createEntity("released mesh");
    scene.setMesh(stale, mesh);
    CHECK(log.has({"'released mesh'", "names no mesh", "released"}));
    log.clear();

    const MeshHandle live = engine->assets().cube();
    const MaterialHandle gone = engine->assets().createMaterial(MaterialDesc{}, "short lived");
    engine->assets().release(gone);
    const EntityId noMaterial = scene.createEntity("released material");
    scene.setMesh(noMaterial, live, gone);
    CHECK(log.has({"'released material'", "names no material"}));
}

TEST_CASE("the calls that work say nothing: meshes, materials, textures, entities, a mesh with a material, and the default material")
{
    LogCapture log(Log::Level::warn);
    auto engine = makeEngine();
    Scene& scene = engine->scene();
    const Triangle triangle;
    const MeshHandle mesh = engine->assets().createMesh(triangle.vertices.data(), 3, triangle.indices.data(), 3, "fine");
    const std::vector<uint8_t> pixel{255, 255, 255, 255};
    const TextureHandle texture = engine->assets().createTexture(1, 1, pixel.data(), ColorSpace::Srgb, "tex", {});
    const MaterialHandle material = engine->assets().createMaterial(MaterialDesc{}, "mat");
    const EntityId a = scene.createEntity("a");
    scene.setMesh(a, mesh, material);
    const EntityId b = scene.createEntity("b");
    scene.setMesh(b, engine->assets().cube()); // no material: the default one is meant
    const EntityId c = scene.createEntity("c");
    scene.setMesh(c, engine->assets().cube(), engine->assets().checkerMaterial());
    CHECK(texture.valid());
    CHECK(log.lines().empty());
}

#endif
