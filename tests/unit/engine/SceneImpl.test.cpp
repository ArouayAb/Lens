// Tests of SceneImpl: the entities of a world, their parts and the objects that give them behaviour, on top of EnTT.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include <lens/Api.hpp>
#include "engine/SceneImpl.hpp"
#include "engine/EntitySystem.hpp"
#include "util/Errors.hpp"
#include "NullWorld.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // An entity object that counts how often it was released, and how often onDestroy was called, to prove who owns the objects.
    class Probe final : public Entity {
    public:
        explicit Probe(int* released, int* destroyHooks = nullptr) : released_(released), destroyHooks_(destroyHooks) {}
        void onDestroy() override
        {
            if (destroyHooks_ != nullptr) ++*destroyHooks_;
        }
        void release() override
        {
            ++*released_;
            delete this;
        }

    private:
        int* released_;
        int* destroyHooks_;
    };

    void collect(EntityId entity, void* userData)
    {
        static_cast<std::vector<EntityId>*>(userData)->push_back(entity);
    }

} // namespace

TEST_CASE("a new entity has its name and a default transform, and a missing name is an empty one")
{
    World world;
    const EntityId named = world.scene.createEntity("Crate");
    const EntityId unnamed = world.scene.createEntity(nullptr);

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
    const EntityId first = world.scene.createEntity("Twin");
    world.scene.createEntity("Twin");
    CHECK(world.scene.find("Twin") == first);
    CHECK(world.scene.find("Nobody") == NullEntityId);
    CHECK(world.scene.find(nullptr) == NullEntityId);
    CHECK(world.scene.find("") == NullEntityId); // nothing here has an empty name
    const EntityId unnamed = world.scene.createEntity(nullptr);
    CHECK(world.scene.find("") == unnamed);
}

TEST_CASE("a destroyed entity stops existing, and a new entity in its slot has a different id")
{
    World world;
    const EntityId old = world.scene.createEntity("Old");
    world.scene.destroy(old);
    CHECK_FALSE(world.scene.exists(old));
    CHECK(world.scene.entityCount() == 0);

    const EntityId reused = world.scene.createEntity("New");
    CHECK(reused != old);                     // the version in the id tells them apart
    CHECK_FALSE(world.scene.exists(old));     // the stale id is not mistaken for the new entity
    CHECK(world.scene.exists(reused));
    CHECK_FALSE(world.scene.exists(NullEntityId));
}

TEST_CASE("using an entity that does not exist reports an error and returns harmless defaults")
{
    World world;
    const EntityId gone = world.scene.createEntity("Gone");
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
    CHECK(world.scene.object(gone) == nullptr);
    CHECK(std::string(world.scene.typeName(gone)).empty());
}

TEST_CASE("an entity gets a mesh, a camera, a light and a point light, and only those it was given")
{
    World world;
    const EntityId entity = world.scene.createEntity("Thing");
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
    const EntityId entity = world.scene.createEntity("Bare");
    CHECK(world.scene.camera(entity).nearPlane == CameraSettings{}.nearPlane);
    CHECK(world.scene.light(entity).intensity == DirectionalLight{}.intensity);
    CHECK(world.scene.pointLight(entity).radius == PointLight{}.radius);
}

TEST_CASE("only a camera can be the active camera, and destroying it leaves none")
{
    World world;
    const EntityId camera = world.scene.createEntity("Camera");
    const EntityId plain = world.scene.createEntity("Plain");
    CHECK(world.scene.activeCamera() == NullEntityId);

    setLastError("");
    world.scene.setActiveCamera(plain);
    CHECK(world.scene.activeCamera() == NullEntityId);
    CHECK(std::string(lastError()).find("not a camera") != std::string::npos);

    world.scene.setCamera(camera, {});
    world.scene.setActiveCamera(camera);
    CHECK(world.scene.activeCamera() == camera);

    world.scene.destroy(camera);
    CHECK(world.scene.activeCamera() == NullEntityId);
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
    const EntityId a = world.scene.createEntity("A");
    const EntityId b = world.scene.createEntity("B");
    const EntityId c = world.scene.createEntity("C");
    world.scene.destroy(b);

    std::vector<EntityId> seen;
    world.scene.forEach(&collect, &seen);
    CHECK(seen.size() == 2);
    CHECK(((seen[0] == a && seen[1] == c) || (seen[0] == c && seen[1] == a)));
}

TEST_CASE("destroyLater waits for flushDestroyed, and an entity queued twice is destroyed once")
{
    World world;
    const EntityId entity = world.scene.createEntity("Doomed");
    const EntityId survivor = world.scene.createEntity("Survivor");
    world.scene.destroyLater(entity);
    world.scene.destroyLater(entity);
    CHECK(world.scene.exists(entity)); // not yet

    setLastError("");
    world.scene.flushDestroyed();
    CHECK_FALSE(world.scene.exists(entity));
    CHECK(world.scene.exists(survivor));
    CHECK(std::string(lastError()).empty()); // the second request found nothing to destroy and said nothing
}

TEST_CASE("objects belong to the scene: they are released with their entity and with the scene")
{
    int released = 0;
    {
        World world;
        const EntityId a = world.scene.createEntity("A");
        const EntityId b = world.scene.createEntity("B");
        CHECK(world.scene.attach(a, new Probe(&released)));
        CHECK(world.scene.attach(b, new Probe(&released)));
        CHECK(world.scene.object(a) != nullptr);
        CHECK(world.scene.object(a) != world.scene.object(b));
        CHECK(std::string(world.scene.typeName(a)).empty()); // added from code: no registered name

        world.scene.destroy(a);
        CHECK(released == 1);
        CHECK(world.scene.object(a) == nullptr);
    }
    CHECK(released == 2); // the scene took the rest with it
}

TEST_CASE("onDestroy runs while the entity still exists, when it is destroyed, and not when the whole scene goes away")
{
    int released = 0;
    int hooks = 0;
    {
        World world;
        const EntityId a = world.scene.createEntity("A");
        const EntityId b = world.scene.createEntity("B");
        world.scene.attach(a, new Probe(&released, &hooks));
        world.scene.attach(b, new Probe(&released, &hooks));
        world.scene.destroy(a);
        CHECK(hooks == 1);
        CHECK(released == 1);
        world.scene.destroyLater(b);
        CHECK(hooks == 1); // not yet
        world.scene.flushDestroyed();
        CHECK(hooks == 2);
    }
    CHECK(hooks == 2);
    CHECK(released == 2);

    // A scene that goes away with entities in it releases their objects without the hook.
    int released2 = 0;
    int hooks2 = 0;
    {
        World world;
        world.scene.attach(world.scene.createEntity("C"), new Probe(&released2, &hooks2));
    }
    CHECK(released2 == 1);
    CHECK(hooks2 == 0);
}

TEST_CASE("an entity has at most one object: a second one is refused and released at once")
{
    int released = 0;
    World world;
    const EntityId entity = world.scene.createEntity("Busy");
    CHECK(world.scene.attach(entity, new Probe(&released)));
    Entity* first = world.scene.object(entity);

    setLastError("");
    CHECK_FALSE(world.scene.attach(entity, new Probe(&released)));
    CHECK(released == 1); // the refused one
    CHECK(world.scene.object(entity) == first);
    CHECK(std::string(lastError()).find("already has an object") != std::string::npos);
}

TEST_CASE("an object added to an entity that does not exist is released at once and the error is reported")
{
    int released = 0;
    World world;
    const EntityId gone = world.scene.createEntity("Gone");
    world.scene.destroy(gone);
    setLastError("");
    CHECK_FALSE(world.scene.attach(gone, new Probe(&released)));
    CHECK(released == 1); // ownership was handed over, so it is ours to free
    CHECK_FALSE(std::string(lastError()).empty());

    CHECK_FALSE(world.scene.attach(gone, static_cast<Entity*>(nullptr))); // nothing to add
}

TEST_CASE("an object is bound to its entity and the services of the scene")
{
    int released = 0;
    World world;
    const EntityId entity = world.scene.createEntity("Bound");
    Probe& probe = world.scene.attach<Probe>(entity, &released);
    CHECK(probe.id() == entity);
    CHECK(std::string(probe.name()) == "Bound");
    CHECK(&probe.scene() == &world.scene);
    CHECK(&probe.assets() == &world.assets);
    probe.transform().position = {1, 2, 3};
    CHECK(world.scene.transform(entity).position.y == 2.0f);

    world.update(0.25, 3.5); // the services follow the frame
    CHECK(probe.deltaTime() == 0.25);
    CHECK(probe.time() == 3.5);
    CHECK(&probe.input() == &world.input);
}

TEST_CASE("spawn makes an entity with its object, and get finds the object as its own type")
{
    int released = 0;
    World world;
    Probe& probe = world.scene.spawn<Probe>("Spawned", &released);
    CHECK(std::string(probe.name()) == "Spawned");
    CHECK(world.scene.exists(probe.id()));
    CHECK(world.scene.get<Probe>(probe.id()) == &probe);
    CHECK(world.scene.get<Probe>(world.scene.createEntity("Plain")) == nullptr); // no object
    CHECK(world.scene.entityCount() == 2);
}

TEST_CASE("entity types can be attached and spawned by registered name, and an unknown name is reported")
{
    World world;
    const EntityId entity = world.scene.createEntity("Spinner");
    CHECK(world.scene.attach(entity, "Spin"));
    CHECK(world.scene.object(entity) != nullptr);
    CHECK(std::string(world.scene.typeName(entity)) == "Spin");

    const EntityId spawned = world.scene.spawnType("Orbit", "Moon");
    REQUIRE(spawned != NullEntityId);
    CHECK(std::string(world.scene.name(spawned)) == "Moon");
    CHECK(std::string(world.scene.typeName(spawned)) == "Orbit");

    setLastError("");
    const size_t before = world.scene.entityCount();
    CHECK_FALSE(world.scene.attach(world.scene.createEntity("Other"), "NoSuchType"));
    CHECK(world.scene.spawnType("NoSuchType") == NullEntityId);
    CHECK(world.scene.entityCount() == before + 1); // spawnType made nothing, the createEntity above made one
    CHECK(std::string(lastError()).find("Unknown entity type") != std::string::npos);
    CHECK_FALSE(world.scene.attach(entity, static_cast<const char*>(nullptr)));
    CHECK_FALSE(world.scene.attach(entity, "Orbit")); // it already has an object
}

TEST_CASE("the engine can ask which entities have objects that are new, and mark them started")
{
    int released = 0; // before the world: the world's destructor releases the object, which counts into this
    World world;
    const EntityId none = world.scene.createEntity("None");
    const EntityId entity = world.scene.createEntity("One");
    world.scene.attach(entity, new Probe(&released));

    const std::vector<EntityId> withObjects = world.scene.entitiesWithObjects();
    REQUIRE(withObjects.size() == 1);
    CHECK(withObjects[0] == entity);
    (void)none;

    CHECK(world.scene.objectNeedsStart(entity));
    world.scene.markObjectStarted(entity);
    CHECK_FALSE(world.scene.objectNeedsStart(entity));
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
    std::vector<EntityId> created(1); // room for only one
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
    CHECK(world.scene.find("B") != NullEntityId);
    std::filesystem::remove(path);
}
