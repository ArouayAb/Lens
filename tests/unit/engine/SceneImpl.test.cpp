// Tests of SceneImpl: the entities of a world, their parts and their scripts, on top of EnTT.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include <lens/Api.hpp>
#include "engine/SceneImpl.hpp"
#include "engine/ScriptSystem.hpp"
#include "util/Errors.hpp"
#include "NullWorld.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // A script that counts how often it was destroyed, to prove who owns scripts.
    class Probe final : public Script {
    public:
        explicit Probe(int* destroyed) : destroyed_(destroyed) {}
        void destroy() override
        {
            ++*destroyed_;
            delete this;
        }

    private:
        int* destroyed_;
    };

    void collect(Entity entity, void* userData)
    {
        static_cast<std::vector<Entity>*>(userData)->push_back(entity);
    }

} // namespace

TEST_CASE("a new entity has its name and a default transform, and a missing name is an empty one")
{
    World world;
    const Entity named = world.scene.createEntity("Crate");
    const Entity unnamed = world.scene.createEntity(nullptr);

    CHECK(world.scene.exists(named));
    CHECK(std::string(world.scene.name(named)) == "Crate");
    CHECK(std::string(world.scene.name(unnamed)).empty());
    CHECK(world.scene.transform(named).position == Vec3{0.0f, 0.0f, 0.0f});
    CHECK(world.scene.transform(named).scale == Vec3{1.0f, 1.0f, 1.0f});
    CHECK(world.scene.entityCount() == 2);
}

TEST_CASE("find returns the first entity with a name, and nothing for an unknown one")
{
    World world;
    const Entity first = world.scene.createEntity("Twin");
    world.scene.createEntity("Twin");
    CHECK(world.scene.find("Twin") == first);
    CHECK(world.scene.find("Nobody") == NullEntity);
    CHECK(world.scene.find(nullptr) == NullEntity);
    CHECK(world.scene.find("") == NullEntity); // nothing here has an empty name
    const Entity unnamed = world.scene.createEntity(nullptr);
    CHECK(world.scene.find("") == unnamed);
}

TEST_CASE("a destroyed entity stops existing, and a new entity in its slot has a different id")
{
    World world;
    const Entity old = world.scene.createEntity("Old");
    world.scene.destroy(old);
    CHECK_FALSE(world.scene.exists(old));
    CHECK(world.scene.entityCount() == 0);

    const Entity reused = world.scene.createEntity("New");
    CHECK(reused != old);                     // the version in the id tells them apart
    CHECK_FALSE(world.scene.exists(old));     // the stale id is not mistaken for the new entity
    CHECK(world.scene.exists(reused));
    CHECK_FALSE(world.scene.exists(NullEntity));
}

TEST_CASE("using an entity that does not exist reports an error and returns harmless defaults")
{
    World world;
    const Entity gone = world.scene.createEntity("Gone");
    world.scene.destroy(gone);

    setLastError("");
    CHECK(std::string(world.scene.name(gone)).empty());
    CHECK(std::string(lastError()).find("does not exist") != std::string::npos);

    setLastError("");
    world.scene.transform(gone).position = {1, 2, 3}; // writes into a throw-away transform
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK(world.scene.transform(gone).position.x == 1.0f); // the fallback is shared: not a real entity's data
    CHECK(world.scene.transform(world.scene.createEntity("Fresh")).position == Vec3{0, 0, 0});

    setLastError("");
    world.scene.destroy(gone); // twice
    CHECK_FALSE(std::string(lastError()).empty());

    CHECK_FALSE(world.scene.hasMesh(gone));
    CHECK_FALSE(world.scene.hasCamera(gone));
    CHECK_FALSE(world.scene.hasLight(gone));
    CHECK_FALSE(world.scene.hasPointLight(gone));
    CHECK(world.scene.scriptCount(gone) == 0);
    CHECK(std::string(world.scene.scriptType(gone, 0)).empty());
}

TEST_CASE("an entity gets a mesh, a camera, a light and a point light, and only those it was given")
{
    World world;
    const Entity entity = world.scene.createEntity("Thing");
    CHECK_FALSE(world.scene.hasMesh(entity));
    CHECK_FALSE(world.scene.meshRenderer(entity).mesh.valid());
    CHECK_FALSE(world.scene.hasCamera(entity));
    CHECK_FALSE(world.scene.hasLight(entity));
    CHECK_FALSE(world.scene.hasPointLight(entity));

    world.scene.setMesh(entity, MeshHandle{3}, MaterialHandle{4});
    CHECK(world.scene.hasMesh(entity));
    CHECK(world.scene.meshRenderer(entity).mesh == MeshHandle{3});
    CHECK(world.scene.meshRenderer(entity).material == MaterialHandle{4});
    world.scene.setMesh(entity, MeshHandle{5}); // replaces, and a missing material is the default one
    CHECK(world.scene.meshRenderer(entity).mesh == MeshHandle{5});
    CHECK_FALSE(world.scene.meshRenderer(entity).material.valid());

    CameraSettings camera;
    camera.nearPlane = 0.5f;
    world.scene.setCamera(entity, camera);
    CHECK(world.scene.hasCamera(entity));
    CHECK(world.scene.camera(entity).nearPlane == 0.5f);

    DirectionalLight sun;
    sun.intensity = 2.0f;
    world.scene.setLight(entity, sun);
    CHECK(world.scene.hasLight(entity));
    CHECK(world.scene.light(entity).intensity == 2.0f);

    PointLight lamp;
    lamp.radius = 3.0f;
    world.scene.setPointLight(entity, lamp);
    CHECK(world.scene.hasPointLight(entity));
    CHECK(world.scene.pointLight(entity).radius == 3.0f);
}

TEST_CASE("asking for a part an entity does not have gives the default one")
{
    World world;
    const Entity entity = world.scene.createEntity("Bare");
    CHECK(world.scene.camera(entity).nearPlane == CameraSettings{}.nearPlane);
    CHECK(world.scene.light(entity).intensity == DirectionalLight{}.intensity);
    CHECK(world.scene.pointLight(entity).radius == PointLight{}.radius);
}

TEST_CASE("only a camera can be the active camera, and destroying it leaves none")
{
    World world;
    const Entity camera = world.scene.createEntity("Camera");
    const Entity plain = world.scene.createEntity("Plain");
    CHECK(world.scene.activeCamera() == NullEntity);

    setLastError("");
    world.scene.setActiveCamera(plain);
    CHECK(world.scene.activeCamera() == NullEntity);
    CHECK(std::string(lastError()).find("not a camera") != std::string::npos);

    world.scene.setCamera(camera, {});
    world.scene.setActiveCamera(camera);
    CHECK(world.scene.activeCamera() == camera);

    world.scene.destroy(camera);
    CHECK(world.scene.activeCamera() == NullEntity);
}

TEST_CASE("the ambient light has a default and can be changed")
{
    World world;
    CHECK(world.scene.ambient().r == doctest::Approx(0.25f));
    world.scene.setAmbient(Color{0.1f, 0.2f, 0.3f});
    CHECK(world.scene.ambient().g == doctest::Approx(0.2f));
}

TEST_CASE("forEach visits every entity once")
{
    World world;
    const Entity a = world.scene.createEntity("A");
    const Entity b = world.scene.createEntity("B");
    const Entity c = world.scene.createEntity("C");
    world.scene.destroy(b);

    std::vector<Entity> seen;
    world.scene.forEach(&collect, &seen);
    CHECK(seen.size() == 2);
    CHECK(((seen[0] == a && seen[1] == c) || (seen[0] == c && seen[1] == a)));
}

TEST_CASE("destroyLater waits for flushDestroyed, and an entity queued twice is destroyed once")
{
    World world;
    const Entity entity = world.scene.createEntity("Doomed");
    const Entity survivor = world.scene.createEntity("Survivor");
    world.scene.destroyLater(entity);
    world.scene.destroyLater(entity);
    CHECK(world.scene.exists(entity)); // not yet

    setLastError("");
    world.scene.flushDestroyed();
    CHECK_FALSE(world.scene.exists(entity));
    CHECK(world.scene.exists(survivor));
    CHECK(std::string(lastError()).empty()); // the second request found nothing to destroy and said nothing
}

TEST_CASE("scripts belong to the scene: they are destroyed with their entity and with the scene")
{
    int destroyed = 0;
    {
        World world;
        const Entity a = world.scene.createEntity("A");
        const Entity b = world.scene.createEntity("B");
        world.scene.addScript(a, new Probe(&destroyed));
        world.scene.addScript(a, new Probe(&destroyed));
        world.scene.addScript(b, new Probe(&destroyed));
        CHECK(world.scene.scriptCount(a) == 2);
        CHECK(world.scene.scriptCount(b) == 1);
        CHECK(std::string(world.scene.scriptType(a, 0)).empty()); // added from code: no registered name

        world.scene.destroy(a);
        CHECK(destroyed == 2);
    }
    CHECK(destroyed == 3); // the scene took the rest with it
}

TEST_CASE("a script added to an entity that does not exist is destroyed at once and the error is reported")
{
    int destroyed = 0;
    World world;
    const Entity gone = world.scene.createEntity("Gone");
    world.scene.destroy(gone);
    setLastError("");
    world.scene.addScript(gone, new Probe(&destroyed));
    CHECK(destroyed == 1); // ownership was handed over, so it is ours to free
    CHECK_FALSE(std::string(lastError()).empty());

    world.scene.addScript(gone, static_cast<Script*>(nullptr)); // nothing to add, nothing to report
}

TEST_CASE("scripts can be added by registered name, and an unknown name is reported")
{
    World world;
    const Entity entity = world.scene.createEntity("Spinner");
    CHECK(world.scene.addScript(entity, "Spin"));
    CHECK(world.scene.scriptCount(entity) == 1);
    CHECK(std::string(world.scene.scriptType(entity, 0)) == "Spin");
    CHECK(std::string(world.scene.scriptType(entity, 1)).empty()); // past the end

    setLastError("");
    CHECK_FALSE(world.scene.addScript(entity, "NoSuchScript"));
    CHECK(world.scene.scriptCount(entity) == 1);
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK_FALSE(world.scene.addScript(entity, static_cast<const char*>(nullptr)));
}

TEST_CASE("the engine can ask which scripts are new, and mark them started")
{
    World world;
    const Entity none = world.scene.createEntity("None");
    const Entity entity = world.scene.createEntity("One");
    int destroyed = 0;
    world.scene.addScript(entity, new Probe(&destroyed));
    world.scene.addScript(entity, new Probe(&destroyed));

    const std::vector<Entity> withScripts = world.scene.entitiesWithScripts();
    REQUIRE(withScripts.size() == 1);
    CHECK(withScripts[0] == entity);
    (void)none;

    CHECK(world.scene.scriptNeedsStart(entity, 0));
    CHECK(world.scene.scriptNeedsStart(entity, 1));
    world.scene.markScriptStarted(entity, 0);
    CHECK_FALSE(world.scene.scriptNeedsStart(entity, 0));
    CHECK(world.scene.scriptNeedsStart(entity, 1));
    CHECK(world.scene.scriptAt(entity, 1) != nullptr);
}

TEST_CASE("instantiating a model makes one entity per part, and reports the parts that did not fit")
{
    World world;
    const ModelHandle model = world.assets.loadModel(sampleModel);
    REQUIRE(model.valid());
    const size_t parts = world.assets.model(model).parts.size();
    REQUIRE(parts >= 2);

    Transform root;
    root.position = {10.0f, 0.0f, 0.0f};
    std::vector<Entity> created(1); // room for only one
    CHECK(world.scene.instantiate(model, root, created.data(), created.size()) == parts);
    CHECK(world.scene.entityCount() == parts);
    CHECK(world.scene.exists(created[0]));
    CHECK(world.scene.transform(created[0]).position.x > 5.0f); // placed relative to the root

    CHECK(world.scene.instantiate(model, root, nullptr, 0) == parts); // the entities are not asked for

    setLastError("");
    CHECK(world.scene.instantiate(ModelHandle{12345}, root, nullptr, 0) == 0);
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("loading a scene file reports a missing file and counts what a good file creates")
{
    World world;
    setLastError("");
    CHECK(world.scene.loadFile("/definitely/not/here.json") == -1);
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK(world.scene.loadFile(nullptr) == -1);

    const auto path = writeTempFile("lens_scene_impl_load.json", R"({ "entities": [ { "name": "A" }, { "name": "B" } ] })");
    CHECK(world.scene.loadFile(path.string().c_str()) == 2);
    CHECK(world.scene.find("B") != NullEntity);
    std::filesystem::remove(path);
}
