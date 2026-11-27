#include "World.hpp"
#include "Layers.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace Collector {

    namespace {

        constexpr float coinSize = 0.5f;
        constexpr float hazardSize = 0.9f;
        constexpr float playerSize = 0.8f;
        constexpr float wallHeight = 0.8f;
        constexpr float wallThickness = 0.5f;

        // Coins glow gold and hazards red, on the floor around them: the point lights take their position from the entity.
        constexpr Lens::PointLight coinGlow{{1.0f, 0.72f, 0.2f}, 1.4f, 2.6f};
        constexpr Lens::PointLight hazardGlow{{1.0f, 0.12f, 0.08f}, 3.2f, 4.6f};
        constexpr Lens::PointLight playerGlow{{0.45f, 0.85f, 1.0f}, 2.4f, 5.0f}; // the orb lights the floor and the coins around it

        // The sizes of the models are what the artist made; these scales bring them to the size the rules use (a coin is 0.35 around, a hazard 0.5).
        constexpr float coinModelScale = 1.0f;   // 0.74 wide as made
        constexpr float hazardModelScale = 0.85f; // 1.18 wide as made
        constexpr float playerModelScale = 1.3f; // the shell is 0.6 wide as made

        // A box with its sides facing out, and uvs that count `tileSize` world units to one repeat of the picture (v grows downwards, as in images).
        Lens::MeshData makeTiledBox(const Lens::Vec3& size, float tileSize)
        {
            struct Face {
                Lens::Vec3 normal;
                Lens::Vec3 u; // to the right, seen from outside
                Lens::Vec3 v; // up
            };
            const Face faces[6] = {
                {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},   {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
                {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},  {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
            };
            const Lens::Vec3 half = size * 0.5f;
            Lens::MeshData mesh;
            for (const Face& face : faces) {
                const float hu = std::abs(face.u.x * half.x + face.u.y * half.y + face.u.z * half.z);
                const float hv = std::abs(face.v.x * half.x + face.v.y * half.y + face.v.z * half.z);
                const float hn = std::abs(face.normal.x * half.x + face.normal.y * half.y + face.normal.z * half.z);
                const Lens::Vec3 centre = face.normal * hn;
                const auto base = static_cast<uint32_t>(mesh.vertices.size());
                // bottom-left, bottom-right, top-right, top-left
                for (const auto& [su, sv] : {std::pair{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}}) {
                    mesh.vertices.push_back({centre + face.u * (su * hu) + face.v * (sv * hv), face.normal,
                                             {(su * hu + hu) / tileSize, (hv - sv * hv) / tileSize}});
                }
                for (const uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
                    mesh.indices.push_back(base + index);
                }
            }
            return mesh;
        }

    } // namespace

    World::World(Lens::Engine& engine, const Palette& palette, const Sounds& sounds) : engine_(engine), palette_(palette), sounds_(sounds) {}

    World::~World()
    {
        clear();
    }

    Lens::EntityId World::spawn(const char* name, const Lens::Vec3& position, const Lens::Vec3& scale, Lens::MaterialHandle material)
    {
        Lens::Scene& scene = engine_.scene();
        const Lens::EntityId entity = scene.create(name).setMesh(palette_.cube, material);
        Lens::Transform& transform = scene.transform(entity);
        transform.position = position;
        transform.scale = scale;
        spawned_.push_back(entity);
        return entity;
    }

    void World::addSphereCollider(Lens::EntityId entity, float radius, bool trigger, uint32_t layer, uint32_t mask)
    {
        // The sphere takes the largest scale of the entity (a model is sized by its root), so the size asked for is the radius over that.
        const Lens::Vec3 scale = engine_.scene().transform(entity).scale;
        const float largest = std::max({std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z), 1e-6f});
        Lens::Collider collider;
        collider.shape = Lens::ColliderShape::Sphere;
        collider.size = {radius / largest, 0.0f, 0.0f};
        collider.trigger = trigger;
        collider.layer = layer;
        collider.mask = mask;
        engine_.scene().setCollider(entity, collider);
    }

    Lens::EntityId World::spawnWall(const char* name, const Lens::Vec3& position, const Lens::Vec3& size)
    {
        // A wall blocks the player, and is a box the size of the wall.
        const auto solid = [&](Lens::EntityId wall, const Lens::Vec3& halfSize) {
            Lens::Collider collider;
            collider.shape = Lens::ColliderShape::Box;
            collider.size = halfSize;
            collider.layer = Layer::wall;
            collider.mask = 0xFFFFFFFFu; // everything that is simulated meets a wall: the player's move, the crates
            engine_.scene().setCollider(wall, collider);
            engine_.scene().setRigidBody(wall, {.type = Lens::BodyType::Static, .friction = 0.6f});
            return wall;
        };
        if (!palette_.fromFiles) {
            return solid(spawn(name, position, size, palette_.wall), {0.5f, 0.5f, 0.5f}); // no asset folder: the plain cube, scaled (the collider takes the scale too)
        }
        const std::array<float, 3> key{size.x, size.y, size.z};
        Lens::MeshHandle& mesh = wallMeshes_[key];
        if (!mesh.valid()) {
            mesh = engine_.assets().createMesh(makeTiledBox(size, Palette::wallTileSize));
            if (!mesh.valid()) {
                throw Lens::Error(Lens::lastError());
            }
        }
        Lens::Scene& scene = engine_.scene();
        const Lens::EntityId entity = scene.create(name).setMesh(mesh, palette_.wall);
        scene.transform(entity).position = position;
        spawned_.push_back(entity);
        return solid(entity, size * 0.5f); // the mesh is the size of the wall already
    }

    Lens::EntityId World::spawnObject(const char* name, Lens::ModelHandle model, const Lens::Vec3& position, float scale,
                                    Lens::MaterialHandle fallbackMaterial, float fallbackScale, Lens::EntityId* body)
    {
        if (!model.valid()) {
            const Lens::EntityId entity = spawn(name, position, Lens::Vec3{fallbackScale}, fallbackMaterial);
            if (body != nullptr) *body = entity;
            return entity;
        }

        // The model comes as one root entity with the parts below it, so moving, turning and removing the root does all of it. The root is sized to
        // the game, and the parts follow in the model's own proportions.
        Lens::Scene& scene = engine_.scene();
        Lens::Transform placement;
        placement.position = position;
        placement.scale = Lens::Vec3{scale};
        const std::vector<Lens::EntityId> entities = scene.instantiate(engine_.assets(), model, placement, name);
        const Lens::EntityId root = entities.front();
        spawned_.push_back(root);
        if (body != nullptr) {
            for (const Lens::EntityId entity : entities) {
                if (scene.hasMesh(entity)) {
                    *body = entity; // the first part with something to draw
                    break;
                }
            }
        }
        return root;
    }

    Lens::MeshHandle World::floorMesh(float halfExtent)
    {
        if (floorMesh_.valid() && floorHalfExtent_ == halfExtent) {
            return floorMesh_;
        }
        const float repeats = (halfExtent * 2.0f) / Palette::floorTileSize;
        const Lens::Vec3 up{0.0f, 1.0f, 0.0f};
        Lens::MeshData quad;
        quad.vertices = {{{-halfExtent, 0.0f, halfExtent}, up, {0.0f, repeats}}, {{halfExtent, 0.0f, halfExtent}, up, {repeats, repeats}},
                         {{halfExtent, 0.0f, -halfExtent}, up, {repeats, 0.0f}}, {{-halfExtent, 0.0f, -halfExtent}, up, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};

        const Lens::MeshHandle mesh = engine_.assets().createMesh(quad);
        if (!mesh.valid()) {
            throw Lens::Error(Lens::lastError());
        }
        floorMesh_ = mesh;
        floorHalfExtent_ = halfExtent;
        return mesh;
    }

    void World::buildArena(float halfExtent)
    {
        const float span = halfExtent * 2.0f;
        // The floor is a flat square at height 0, with the picture repeated over it. It is solid ground for the crates: a static body, a box whose top is the floor.
        const Lens::EntityId floor = engine_.scene().create("Floor").setMesh(floorMesh(halfExtent), palette_.floor);
        Lens::Collider ground;
        ground.shape = Lens::ColliderShape::Box;
        ground.size = {halfExtent + 1.0f, 0.5f, halfExtent + 1.0f};
        ground.offset = {0.0f, -0.5f, 0.0f};
        ground.layer = Layer::wall;
        engine_.scene().setCollider(floor, ground);
        engine_.scene().setRigidBody(floor, {.type = Lens::BodyType::Static, .friction = 0.7f});
        spawned_.push_back(floor);

        const float outside = halfExtent + wallThickness * 0.5f;
        const float wallLength = span + wallThickness * 2.0f;
        spawnWall("Wall North", {0.0f, wallHeight * 0.5f, -outside}, {wallLength, wallHeight, wallThickness});
        spawnWall("Wall South", {0.0f, wallHeight * 0.5f, outside}, {wallLength, wallHeight, wallThickness});
        spawnWall("Wall West", {-outside, wallHeight * 0.5f, 0.0f}, {wallThickness, wallHeight, span});
        spawnWall("Wall East", {outside, wallHeight * 0.5f, 0.0f}, {wallThickness, wallHeight, span});
    }

    Lens::Fog World::arenaFog()
    {
        return {.color = {0.5f, 0.6f, 0.75f}, .density = 0.045f, .start = 5.0f, .heightFalloff = 0.05f};
    }

    void World::build(const LevelLayout& layout)
    {
        clear();
        Lens::Scene& scene = engine_.scene();
        if (!fogSet_) { // once: later rounds leave the fog as the player has it
            scene.setFog(arenaFog());
            fogSet_ = true;
        }

        buildArena(layout.halfExtent);

        // The player
        constexpr float playerHeight = playerSize * 0.5f + 0.05f;
        player_ = spawnObject("Player", palette_.playerModel, {layout.playerStart.x, playerHeight, layout.playerStart.y}, playerModelScale, 
                              palette_.player, playerSize, &playerBody_);
        playerBodyMesh_ = palette_.playerModel.valid() ? scene.meshRenderer(playerBody_).mesh : palette_.cube;
        playerMaterial_ = palette_.player;
        if (palette_.playerModel.valid()) scene.setPointLight(player_, playerGlow);
        // The player is a kinematic body: the game moves it (Physics::move, which the walls stop), and as it goes it shoves the crates out of its way.
        addSphereCollider(player_, playerRadius, false, Layer::player, Layer::wall | Layer::crate);
        scene.setRigidBody(player_, {.type = Lens::BodyType::Kinematic});
        PlayerController::Config controls;
        controls.groundHeight = playerHeight;
        controls.moveX = engine_.actions().find("move_x");
        controls.moveY = engine_.actions().find("move_y");
        playerController_ = &scene.attach<PlayerController>(player_, controls);

        // The coins
        for (size_t i = 0; i < layout.coins.size(); ++i) {
            const Lens::Vec2 at = layout.coins[i];
            Spinner::Config spin;
            spin.phase = static_cast<float>(i) * 0.9f;
            const Lens::EntityId coin = spawnObject("Coin", palette_.coinModel, {at.x, spin.baseHeight, at.y}, coinModelScale, palette_.coin, coinSize);
            addSphereCollider(coin, coinRadius, true, Layer::coin, Layer::player);
            scene.attach<Spinner>(coin, spin);
            scene.setPointLight(coin, coinGlow);
            coins_.push_back(coin);
        }

        // The hazards start where their path puts them at time 0, so they are already in place on the first frame.
        for (const HazardPath& path : layout.hazards) {
            const Lens::Vec2 at = path.positionAt(0.0f);
            constexpr float hazardHeight = hazardSize * 0.5f;
            const Lens::EntityId hazard = spawnObject("Hazard", palette_.hazardModel, {at.x, hazardHeight, at.y}, hazardModelScale, palette_.hazard, hazardSize);
            addSphereCollider(hazard, hazardRadius, true, Layer::hazard, Layer::player);
            scene.attach<Patrol>(hazard, path, hazardHeight);
            scene.setPointLight(hazard, hazardGlow);
            hazards_.push_back(hazard);
        }

        // Crates, dropped from a little above the floor: dynamic bodies that fall, land, and are pushed about by the player.
        constexpr float crateSize = 0.9f;
        const float reach = layout.halfExtent * 0.5f;
        const Lens::Vec2 crateSpots[] = {{-reach, -reach}, {reach, -reach * 0.9f}, {-reach * 0.8f, reach * 1.1f}, {reach * 1.1f, reach}};
        for (size_t i = 0; i < std::size(crateSpots); ++i) {
            const Lens::EntityId crate = spawn("Crate", {crateSpots[i].x, 0.6f + static_cast<float>(i) * 0.7f, crateSpots[i].y}, Lens::Vec3{crateSize}, palette_.wall);
            Lens::Collider box;
            box.shape = Lens::ColliderShape::Box;
            box.layer = Layer::crate; // a unit box: the entity's scale makes it the size of the crate
            scene.setCollider(crate, box);
            scene.setRigidBody(crate, {.type = Lens::BodyType::Dynamic, .mass = 2.0f, .friction = 0.6f, .restitution = 0.1f, .linearDamping = 0.1f, .angularDamping = 0.3f});
            scene.attach<CrateSound>(crate, engine_.audio(), sounds_.crate);
        }

        // The light and the camera
        const Lens::EntityId sun = scene.create("Sun").setLight({.direction = {-0.4f, -1.0f, -0.6f}, .color = {1.0f, 0.96f, 0.9f}, .intensity = 0.6f});
        scene.setAmbient({0.2f, 0.21f, 0.26f}); // a little blue: the shadowed side of things (used when the environment is switched off, F6)

        // The sky: a bright afternoon, with the haze of the sun in the direction the sun is. It lights the floor and the things on it from all around,
        // gives the shiny ones something to reflect and is the background. (The sun itself is the light above: the sky has only its haze.)
        // (A new round builds the world again; the sky is made once and found again by its name.)
        Lens::EnvironmentHandle environment = engine_.assets().findEnvironment("Collector sky");
        if (!environment.valid()) {
            Lens::SkyDesc sky;
            sky.zenith = {0.12f, 0.24f, 0.5f};
            sky.horizon = {0.5f, 0.6f, 0.75f};
            sky.ground = {0.1f, 0.1f, 0.12f};
            sky.sunDirection = {-0.4f, -1.0f, -0.6f};
            sky.sunGlow = {1.0f, 0.8f, 0.55f};
            sky.sunGlowStrength = 0.6f;
            sky.intensity = 0.8f;
            environment = engine_.assets().createSkyEnvironment(sky, "Collector sky");
        }
        scene.setEnvironment(environment);
        spawned_.push_back(sun);

        const Lens::EntityId camera = scene.create("Camera").setCamera();
        spawned_.push_back(camera);
        ChaseCamera::Config chase;
        // Start already at the right place instead of swooping in on the first frame.
        scene.transform(camera).position = scene.transform(player_).position + chase.offset;
        scene.transform(camera).rotation = Lens::Quat::lookRotation(-chase.offset);
        scene.attach<ChaseCamera>(camera, player_, chase);
        scene.setActiveCamera(camera);
    }

    void World::clear()
    {
        Lens::Scene& scene = engine_.scene();
        for (const Lens::EntityId entity : spawned_) {
            if (scene.exists(entity)) {
                scene.destroy(entity);
            }
        }
        spawned_.clear();
        coins_.clear();
        hazards_.clear();
        playerBody_ = Lens::NullEntityId;
        player_ = Lens::NullEntityId;
        playerController_ = nullptr;
        playerMaterial_ = {};
    }

    Lens::Vec2 World::groundPositionOf(Lens::EntityId entity) const
    {
        const Lens::Vec3 position = engine_.scene().transform(entity).position;
        return {position.x, position.z};
    }

    void World::removeCoin(size_t index)
    {
        const Lens::EntityId coin = coins_.at(index);
        engine_.scene().destroy(coin); // the model's parts go with it
        coins_.erase(coins_.begin() + static_cast<std::ptrdiff_t>(index));
    }

    void World::setPlayerControlled(bool controlled)
    {
        if (playerController_ != nullptr) {
            playerController_->setEnabled(controlled);
        }
    }

    void World::setPlayerMaterial(Lens::MaterialHandle material)
    {
        if (player_.isNull() || material == playerMaterial_) {
            return;
        }
        engine_.scene().setMesh(playerBody_, playerBodyMesh_, material);
        playerMaterial_ = material;
    }

} // Collector
