#include "World.hpp"

#include <cmath>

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

    } // namespace

    World::World(Lens::Engine& engine, const Palette& palette) : engine_(engine), palette_(palette) {}

    World::~World()
    {
        clear();
    }

    Lens::Entity World::spawn(const char* name, const Lens::Vec3& position, const Lens::Vec3& scale, Lens::MaterialHandle material)
    {
        Lens::Scene& scene = engine_.scene();
        const Lens::Entity entity = scene.create(name).setMesh(palette_.cube, material);
        Lens::Transform& transform = scene.transform(entity);
        transform.position = position;
        transform.scale = scale;
        spawned_.push_back(entity);
        return entity;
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
        // The floor is a flat square at height 0, with the picture repeated over it.
        spawned_.push_back(engine_.scene().create("Floor").setMesh(floorMesh(halfExtent), palette_.floor));

        const float outside = halfExtent + wallThickness * 0.5f;
        const float wallLength = span + wallThickness * 2.0f;
        spawn("Wall North", {0.0f, wallHeight * 0.5f, -outside}, {wallLength, wallHeight, wallThickness}, palette_.wall);
        spawn("Wall South", {0.0f, wallHeight * 0.5f, outside}, {wallLength, wallHeight, wallThickness}, palette_.wall);
        spawn("Wall West", {-outside, wallHeight * 0.5f, 0.0f}, {wallThickness, wallHeight, span}, palette_.wall);
        spawn("Wall East", {outside, wallHeight * 0.5f, 0.0f}, {wallThickness, wallHeight, span}, palette_.wall);
    }

    void World::build(const LevelLayout& layout)
    {
        clear();
        Lens::Scene& scene = engine_.scene();

        buildArena(layout.halfExtent);

        // The player
        constexpr float playerHeight = playerSize * 0.5f + 0.05f;
        player_ = spawn("Player", {layout.playerStart.x, playerHeight, layout.playerStart.y}, Lens::Vec3{playerSize}, palette_.player);
        playerMaterial_ = palette_.player;
        PlayerController::Config controls;
        controls.halfExtent = layout.halfExtent;
        controls.radius = playerRadius;
        controls.groundHeight = playerHeight;
        playerController_ = &scene.addScript<PlayerController>(player_, controls);

        // The coins
        for (size_t i = 0; i < layout.coins.size(); ++i) {
            const Lens::Vec2 at = layout.coins[i];
            Spinner::Config spin;
            spin.phase = static_cast<float>(i) * 0.9f;
            const Lens::Entity coin = spawn("Coin", {at.x, spin.baseHeight, at.y}, Lens::Vec3{coinSize}, palette_.coin);
            scene.addScript<Spinner>(coin, spin);
            scene.setPointLight(coin, coinGlow);
            coins_.push_back(coin);
        }

        // The hazards start where their path puts them at time 0, so they are already in place on the first frame.
        for (const HazardPath& path : layout.hazards) {
            const Lens::Vec2 at = path.positionAt(0.0f);
            constexpr float hazardHeight = hazardSize * 0.5f;
            const Lens::Entity hazard = spawn("Hazard", {at.x, hazardHeight, at.y}, Lens::Vec3{hazardSize}, palette_.hazard);
            scene.addScript<Patrol>(hazard, path, hazardHeight);
            scene.setPointLight(hazard, hazardGlow);
            hazards_.push_back(hazard);
        }

        // The light and the camera
        const Lens::Entity sun = scene.create("Sun").setLight({.direction = {-0.4f, -1.0f, -0.6f}, .color = {1.0f, 0.96f, 0.9f}, .intensity = 0.6f});
        scene.setAmbient({0.2f, 0.21f, 0.26f}); // a little blue: the shadowed side of things
        spawned_.push_back(sun);

        const Lens::Entity camera = scene.create("Camera").setCamera();
        spawned_.push_back(camera);
        ChaseCamera::Config chase;
        // Start already at the right place instead of swooping in on the first frame.
        scene.transform(camera).position = scene.transform(player_).position + chase.offset;
        scene.transform(camera).rotation = Lens::Quat::lookRotation(-chase.offset);
        scene.addScript<ChaseCamera>(camera, player_, chase);
        scene.setActiveCamera(camera);
    }

    void World::clear()
    {
        Lens::Scene& scene = engine_.scene();
        for (const Lens::Entity entity : spawned_) {
            if (scene.exists(entity)) {
                scene.destroy(entity);
            }
        }
        spawned_.clear();
        coins_.clear();
        hazards_.clear();
        player_ = Lens::NullEntity;
        playerController_ = nullptr;
        playerMaterial_ = {};
    }

    Lens::Vec2 World::groundPositionOf(Lens::Entity entity) const
    {
        const Lens::Vec3 position = engine_.scene().transform(entity).position;
        return {position.x, position.z};
    }

    void World::removeCoin(size_t index)
    {
        engine_.scene().destroy(coins_.at(index));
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
        engine_.scene().setMesh(player_, palette_.cube, material);
        playerMaterial_ = material;
    }

} // Collector
