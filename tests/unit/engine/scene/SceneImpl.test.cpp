// Tests of SceneImpl: the entities of a world, their parts and the objects that give them behaviour, on top of EnTT.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include <lens/Api.hpp>
#include "engine/scene/SceneImpl.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "util/diagnostics/Errors.hpp"
#include "fixtures/NullWorld.hpp"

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

TEST_CASE("instantiating a model makes a root and one entity per node, and reports the entities that did not fit")
{
    World world;
    const ModelHandle model = world.assets.loadModel(sampleModel);
    REQUIRE(model.valid());
    const size_t entities = world.assets.modelEntityCount(model);
    REQUIRE(entities >= 3);

    Transform root;
    root.position = {10.0f, 0.0f, 0.0f};
    std::vector<EntityId> created(1); // room for only one
    CHECK(world.scene.instantiate(model, root, created.data(), created.size()) == entities);
    CHECK(world.scene.entityCount() == entities);
    CHECK(world.scene.exists(created[0]));
    CHECK(world.scene.transform(created[0]).position.x == doctest::Approx(10.0f)); // the root is the first, and has the placement
    CHECK(std::string(world.scene.name(created[0])) == "sample");
    CHECK(world.scene.childCount(created[0]) == entities - 1); // the nodes hang under it

    CHECK(world.scene.instantiate(model, root, nullptr, 0) == entities); // the entities are not asked for
    CHECK(world.scene.instantiate(model, root, "Mine", nullptr, 0) == entities);
    CHECK(world.scene.find("Mine").id != NullEntityId.id);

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

// --- Hierarchy -----------------------------------------------------------------------------------------------

namespace {

    // Writes its entity's name to a list when it is destroyed, so a test can see the order.
    class Witness final : public Entity {
    public:
        explicit Witness(std::vector<std::string>* log) : log_(log) {}
        void onDestroy() override { log_->push_back(name()); }

    private:
        std::vector<std::string>* log_;
    };

} // namespace

TEST_CASE("an entity's transform is relative to its parent, and the world matrix chains the parents")
{
    World world;
    Scene& scene = world.scene;
    const EntityId car = scene.createEntity("Car");
    const EntityId wheel = scene.createEntity("Wheel");
    const EntityId bolt = scene.createEntity("Bolt");
    REQUIRE(scene.setParent(wheel, car, false));
    REQUIRE(scene.setParent(bolt, wheel, false));

    scene.transform(car).position = {10.0f, 0.0f, 0.0f};
    scene.transform(car).rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY());
    scene.transform(wheel).position = {1.0f, 0.0f, 0.0f}; // one unit along the car's own x axis
    scene.transform(bolt).position = {0.0f, 2.0f, 0.0f};

    // A quarter turn about y takes +x to -z.
    const Vec3 wheelInWorld = scene.worldMatrix(wheel)[3].xyz();
    CHECK(wheelInWorld.x == doctest::Approx(10.0f).epsilon(1e-4).scale(1.0));
    CHECK(wheelInWorld.z == doctest::Approx(-1.0f));
    const Vec3 boltInWorld = scene.worldMatrix(bolt)[3].xyz();
    CHECK(boltInWorld.x == doctest::Approx(10.0f).epsilon(1e-4).scale(1.0));
    CHECK(boltInWorld.y == doctest::Approx(2.0f));
    CHECK(boltInWorld.z == doctest::Approx(-1.0f));

    // The Transform of the wheel itself did not change: it is still the numbers that were set.
    CHECK(scene.transform(wheel).position.x == doctest::Approx(1.0f));

    // A scale is inherited too: the wheel is twice as far, and twice as big.
    scene.transform(car).scale = Vec3{2.0f};
    CHECK(scene.worldMatrix(wheel)[3].z == doctest::Approx(-2.0f));
    CHECK(scene.worldTransform(wheel).scale.x == doctest::Approx(2.0f));

    // An entity that does not exist is nowhere in particular.
    CHECK(scene.worldMatrix(EntityId{4242})[3].xyz() == Vec3{0.0f, 0.0f, 0.0f});
}

TEST_CASE("setParent keeps the entity where it is in the world, or keeps its numbers and lets it jump")
{
    World world;
    Scene& scene = world.scene;
    const EntityId player = scene.createEntity("Player");
    scene.transform(player).position = {3.0f, 0.0f, 0.0f};

    const EntityId kept = scene.createEntity("Kept");
    scene.transform(kept).position = {5.0f, 0.0f, 0.0f};
    CHECK(scene.setParent(kept, player)); // keeps the world place by default
    CHECK(scene.transform(kept).position.x == doctest::Approx(2.0f)); // 5 - 3
    CHECK(scene.worldMatrix(kept)[3].x == doctest::Approx(5.0f));

    const EntityId jumped = scene.createEntity("Jumped");
    scene.transform(jumped).position = {5.0f, 0.0f, 0.0f};
    CHECK(scene.setParent(jumped, player, false));
    CHECK(scene.transform(jumped).position.x == doctest::Approx(5.0f));
    CHECK(scene.worldMatrix(jumped)[3].x == doctest::Approx(8.0f)); // 3 + 5

    // The same with a turned and scaled parent, and when the child is taken out again.
    scene.transform(player).rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY());
    scene.transform(player).scale = Vec3{2.0f};
    const Vec3 before = scene.worldMatrix(kept)[3].xyz();
    CHECK(scene.setParent(kept, NullEntityId)); // a root again
    CHECK(scene.parent(kept) == NullEntityId);
    CHECK(scene.transform(kept).position.x == doctest::Approx(before.x));
    CHECK(scene.transform(kept).position.z == doctest::Approx(before.z));
    CHECK(scene.childCount(player) == 1); // only Jumped is left
}

TEST_CASE("the parent, the children and their order are what setParent made them")
{
    World world;
    Scene& scene = world.scene;
    const EntityId a = scene.createEntity("A");
    const EntityId b = scene.createEntity("B");
    const EntityId c = scene.createEntity("C");
    const EntityId other = scene.createEntity("Other");
    scene.setParent(b, a);
    scene.setParent(c, a);

    CHECK(scene.parent(b) == a);
    CHECK(scene.parent(a) == NullEntityId);
    CHECK(scene.childCount(a) == 2);
    CHECK(scene.children(a) == std::vector<EntityId>{b, c}); // in the order they were added

    EntityId first[1];
    CHECK(scene.children(a, first, 1) == 2); // the number there are, however many fit
    CHECK(first[0] == b);
    CHECK(scene.children(a, nullptr, 0) == 2);

    scene.setParent(b, other); // moving it to another parent takes it out of the first list
    CHECK(scene.children(a) == std::vector<EntityId>{c});
    CHECK(scene.children(other) == std::vector<EntityId>{b});
    CHECK(scene.setParent(b, other)); // already there: nothing changes
    CHECK(scene.childCount(other) == 1);

    CHECK(scene.parent(EntityId{4242}) == NullEntityId);
    CHECK(scene.childCount(EntityId{4242}) == 0);
    CHECK(scene.children(EntityId{4242}).empty());
}

TEST_CASE("setParent refuses an entity that does not exist, itself as the parent, and a loop, and says why")
{
    World world;
    Scene& scene = world.scene;
    const EntityId a = scene.createEntity("A");
    const EntityId b = scene.createEntity("B");
    const EntityId c = scene.createEntity("C");
    scene.setParent(b, a);
    scene.setParent(c, b);

    setLastError("");
    CHECK_FALSE(scene.setParent(a, a));
    CHECK(std::string(lastError()).find("own parent") != std::string::npos);
    setLastError("");
    CHECK_FALSE(scene.setParent(a, c)); // c is below a: a would be above itself
    CHECK(std::string(lastError()).find("loop") != std::string::npos);
    CHECK(scene.parent(a) == NullEntityId); // nothing changed
    setLastError("");
    CHECK_FALSE(scene.setParent(EntityId{4242}, a));
    CHECK_FALSE(std::string(lastError()).empty());
    setLastError("");
    CHECK_FALSE(scene.setParent(a, EntityId{4242}));
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK(scene.childCount(a) == 1);
}

TEST_CASE("destroying an entity destroys what is below it, the children first, each with its own onDestroy")
{
    World world;
    SceneImpl& scene = world.scene;
    std::vector<std::string> log;
    const auto make = [&](const char* name, EntityId parent) {
        const EntityId entity = scene.createEntity(name);
        scene.attach<Witness>(entity, &log);
        if (!parent.isNull()) scene.setParent(entity, parent, false);
        return entity;
    };
    const EntityId root = make("root", NullEntityId);
    const EntityId left = make("left", root);
    const EntityId leaf = make("leaf", left);
    const EntityId right = make("right", root);
    const EntityId stranger = make("stranger", NullEntityId);

    scene.destroy(root);
    CHECK(log == std::vector<std::string>{"leaf", "left", "right", "root"}); // below first, in order
    CHECK_FALSE(scene.exists(root));
    CHECK_FALSE(scene.exists(left));
    CHECK_FALSE(scene.exists(leaf));
    CHECK_FALSE(scene.exists(right));
    CHECK(scene.exists(stranger)); // not below it
    CHECK(scene.entityCount() == 1);
}

TEST_CASE("destroying a child takes it out of its parent's list, and destroyLater takes the whole subtree")
{
    World world;
    SceneImpl& scene = world.scene;
    const EntityId parent = scene.createEntity("Parent");
    const EntityId first = scene.createEntity("First");
    const EntityId second = scene.createEntity("Second");
    scene.setParent(first, parent);
    scene.setParent(second, parent);

    scene.destroy(first);
    CHECK(scene.children(parent) == std::vector<EntityId>{second});

    scene.destroyLater(parent);
    scene.destroyLater(second); // already gone by then: no problem
    scene.flushDestroyed();
    CHECK_FALSE(scene.exists(parent));
    CHECK_FALSE(scene.exists(second));
    CHECK(scene.entityCount() == 0);
}

TEST_CASE("a destroyed parent that was the active camera's rig leaves no active camera")
{
    World world;
    SceneImpl& scene = world.scene;
    const EntityId rig = scene.createEntity("Rig");
    const EntityId camera = scene.createEntity("Camera");
    scene.setCamera(camera, CameraSettings{});
    scene.setActiveCamera(camera);
    scene.setParent(camera, rig);
    scene.destroy(rig);
    CHECK(scene.activeCamera() == NullEntityId);
}
