// A stress scene with the size on the command line, for measuring the engine with the profiler (docs/profiling.md): many cubes in several materials, point
// lights that move, a sun with shadows, a sky, and rigid bodies that fall into an arena. Everything that moves is moved by the clock, so at any
// framerate it moves at the same speed, and everything that is random comes from --seed, so two runs make the same scene.
//
// The bodies start in layers over the whole arena, one metre or so above the layer below, so that they all fall together, land and pile up within a few seconds (about 2 s for 4,000 bodies,
// 6 s for 20,000): a profile that is long enough shows the fall, the landing (the most contacts) and the pile at rest (the bodies fall asleep).
//
//   ./build/lens_stress --cubes 5000 --lights 32 --bodies 500 --profile-out runs/stress --profile-warmup 120 --profile-frames 600
//
// The window size, vsync and anti-aliasing are in lens.json, so that every run starts from the same settings.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <lens/lens.hpp>
#include <string>
#include <vector>

namespace {

    constexpr float cubeSpacing = 2.5f;
    constexpr float arenaHalfSize = 10.0f;      // the bodies fall in a square this big, in the middle; the cubes stand around it
    constexpr float arenaMargin = 2.0f;         // the cubes keep this far from the walls of the arena
    constexpr float wallHeight = 6.0f;
    constexpr int maxBodies = 20000;            // the most that --bodies takes: the physics is given room for them (physics.maxBodies)
    constexpr int materialCount = 8;
    constexpr float lightHeight = 3.0f;

    // A small random number generator that gives the same numbers on every machine (std::uniform_real_distribution does not).
    class Random {
    public:
        explicit Random(uint32_t seed) : state_(seed * 2654435761u + 1u) {}
        uint32_t next()
        {
            state_ = state_ * 1664525u + 1013904223u;
            return state_ >> 8;
        }
        float unit() { return static_cast<float>(next() & 0xFFFFu) / 65535.0f; }
        float between(float low, float high) { return low + (high - low) * unit(); }

    private:
        uint32_t state_;
    };

    class StressGame final : public Lens::Game {
    public:
        size_t onOption(const char* const* arguments, size_t count) override
        {
            const std::string option = arguments[0];
            if (option == "--no-sky") {
                sky_ = false;
                return 1;
            }
            int* target = option == "--cubes" ? &cubes_ : option == "--lights" ? &lights_ : option == "--bodies" ? &bodies_ : option == "--seed" ? &seed_ : option == "--particles" ? &particles_ : nullptr;
            if (target == nullptr || count < 2) return 0; // the engine reports "Unknown option" (or the missing value)
            char* end = nullptr;
            const long value = std::strtol(arguments[1], &end, 10);
            if (end == arguments[1] || *end != '\0' || value < 0) return 0;
            *target = static_cast<int>(value);
            return 2;
        }

        [[nodiscard]] const char* usage() const override
        {
            return "  --cubes N     cubes standing around the arena (default 1000)\n"
                   "  --lights N    point lights that move (default 16; the engine draws the 128 nearest the camera)\n"
                   "  --bodies N    rigid bodies that fall into the arena (default 200, at most 20000)\n"
                   "  --particles N particles alive at once, from fountains over the arena (default 0, at most 1000000)\n"
                   "  --seed N      the random numbers of the scene (default 1)\n"
                   "  --no-sky      no sky: the scene is lit by its sun and ambient light only\n";
        }

        void onStart(Lens::Engine& engine, const Lens::GameInfo&) override
        {
            engine_ = &engine;
            bodies_ = std::min(bodies_, maxBodies);
            if (bodies_ + 64 > engine.settings().physics.maxBodies) { // the walls and the floor are bodies too
                Lens::EngineSettings settings = engine.settings();
                settings.physics.maxBodies = bodies_ + 64;
                static_cast<void>(engine.applySettings(settings));
            }
            Random random(static_cast<uint32_t>(seed_));
            makeMaterials();
            makeLevel(random);
            makeLights(random);
            makeBodies(random);
            makeParticles();
            if (sky_) {
                Lens::SkyDesc sky;
                sky.sunGlowStrength = 2.0f;
                engine.scene().setEnvironment(engine.assets().createSkyEnvironment(sky, "Stress sky"));
            }
            camera_ = engine.scene().create("Camera").setCamera({.fovY = Lens::Angle::degrees(60.0f), .nearPlane = 0.1f, .farPlane = 1000.0f});
            engine.scene().setActiveCamera(camera_);
            placeCamera();
        }

        void onUpdate(double) override
        {
            LENS_PROFILE(engine_->profiler(), "Stress: animate");
            placeCamera();
            Lens::Scene& scene = engine_->scene();
            const float time = static_cast<float>(engine_->time()); // by the clock, not by the frame: the scene moves at the same speed at any framerate
            for (size_t i = 0; i < lightIds_.size(); ++i) {
                const float angle = time * 0.5f + static_cast<float>(i) * 6.2831853f / static_cast<float>(lightIds_.size());
                const float radius = arenaHalfSize * 1.5f + static_cast<float>(i % 5) * 2.0f;
                scene.transform(lightIds_[i]).position = {std::cos(angle) * radius, lightHeight + static_cast<float>(i % 3), std::sin(angle) * radius};
            }
            // A quarter of the cubes turn, so the scene has things that move besides the camera and the lights.
            for (size_t i = 0; i < cubeIds_.size(); i += 4) {
                scene.transform(cubeIds_[i]).rotation = Lens::Quat::angleAxis(Lens::Angle::radians(time + static_cast<float>(i)), Lens::Vec3::unitY());
            }
        }

    private:
        void makeMaterials()
        {
            Lens::Assets& assets = engine_->assets();
            for (int i = 0; i < materialCount; ++i) {
                Lens::MaterialDesc desc;
                const float hue = static_cast<float>(i) / static_cast<float>(materialCount);
                desc.baseColor.r = 0.3f + 0.7f * std::fabs(std::sin(hue * 6.2831853f));
                desc.baseColor.g = 0.3f + 0.7f * std::fabs(std::sin(hue * 6.2831853f + 2.1f));
                desc.baseColor.b = 0.3f + 0.7f * std::fabs(std::sin(hue * 6.2831853f + 4.2f));
                desc.metallic = i % 2 == 0 ? 0.0f : 0.9f;
                desc.roughness = 0.2f + 0.1f * static_cast<float>(i % 6);
                materials_.push_back(assets.createMaterial(desc, ("Stress material " + std::to_string(i)).c_str()));
            }
        }

        // The floor, the walls of the arena, and the cubes in a grid around it.
        void makeLevel(Random& random)
        {
            Lens::Scene& scene = engine_->scene();
            const Lens::MeshHandle cube = engine_->assets().cube();
            // A square grid of cells, centred on the arena, with room for all the cubes besides the cells the arena takes.
            const float arenaCells = std::pow((arenaHalfSize + arenaMargin) * 2.0f / cubeSpacing, 2.0f);
            const int side = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<float>(cubes_) + arenaCells))) + 1);
            extent_ = std::max(static_cast<float>(side) * cubeSpacing * 0.5f, arenaHalfSize * 2.0f);

            scene.create("Floor").setMesh(cube, materials_[1]).setCollider({.size = {0.5f, 0.5f, 0.5f}}).setRigidBody({.type = Lens::BodyType::Static}).transform() =
                    {{0.0f, -0.5f, 0.0f}, {}, {extent_ * 2.2f, 1.0f, extent_ * 2.2f}};
            for (int wall = 0; wall < 4; ++wall) {
                const bool alongX = wall < 2;
                const float sign = wall % 2 == 0 ? 1.0f : -1.0f;
                Lens::Transform place;
                place.position = alongX ? Lens::Vec3{sign * (arenaHalfSize + 0.25f), wallHeight * 0.5f, 0.0f} : Lens::Vec3{0.0f, wallHeight * 0.5f, sign * (arenaHalfSize + 0.25f)};
                place.scale = alongX ? Lens::Vec3{0.5f, wallHeight, arenaHalfSize * 2.0f + 1.0f} : Lens::Vec3{arenaHalfSize * 2.0f + 1.0f, wallHeight, 0.5f};
                scene.create("Wall").setMesh(cube, materials_[3]).setCollider({}).setRigidBody({.type = Lens::BodyType::Static}).transform() = place;
            }

            int made = 0;
            for (int row = 0; row < side && made < cubes_; ++row) {
                for (int column = 0; column < side && made < cubes_; ++column) {
                    const float x = (static_cast<float>(column) - static_cast<float>(side - 1) * 0.5f) * cubeSpacing;
                    const float z = (static_cast<float>(row) - static_cast<float>(side - 1) * 0.5f) * cubeSpacing;
                    if (std::fabs(x) < arenaHalfSize + arenaMargin && std::fabs(z) < arenaHalfSize + arenaMargin) continue; // the arena
                    const float height = random.between(0.5f, 2.5f);
                    Lens::Transform place;
                    place.position = {x, height * 0.5f, z};
                    place.scale = {random.between(0.6f, 1.2f), height, random.between(0.6f, 1.2f)};
                    Lens::EntityRef entity = scene.create("Cube").setMesh(cube, materials_[static_cast<size_t>(random.next()) % materials_.size()]);
                    entity.transform() = place;
                    cubeIds_.push_back(entity);
                    ++made;
                }
            }
        }

        void makeLights(Random& random)
        {
            Lens::Scene& scene = engine_->scene();
            scene.create("Sun").setLight({.direction = {-0.4f, -1.0f, -0.3f}, .intensity = 2.0f});
            for (int i = 0; i < lights_; ++i) {
                Lens::PointLight light;
                light.color = Lens::Color{random.between(0.4f, 1.0f), random.between(0.4f, 1.0f), random.between(0.4f, 1.0f)};
                light.intensity = 6.0f;
                light.radius = 12.0f;
                lightIds_.push_back(scene.create("Light").setPointLight(light));
            }
        }

        void makeBodies(Random& random)
        {
            Lens::Scene& scene = engine_->scene();
            const Lens::MeshHandle cube = engine_->assets().cube();
            // A grid of slots over the arena, as many layers of it as the bodies need. A body is a little off its slot, so that they do not stack in perfect columns.
            constexpr float slot = 1.4f;
            const int perSide = static_cast<int>((2.0f * (arenaHalfSize - 1.0f)) / slot);
            const int perLayer = perSide * perSide;
            for (int i = 0; i < bodies_; ++i) {
                const float size = random.between(0.3f, 0.6f);
                const int inLayer = i % perLayer;
                const float layer = static_cast<float>(i / perLayer);
                Lens::Transform place;
                place.position = {-arenaHalfSize + 1.0f + (static_cast<float>(inLayer % perSide) + 0.5f) * slot + random.between(-0.15f, 0.15f), 3.0f + layer * slot + random.between(0.0f, 0.3f),
                                  -arenaHalfSize + 1.0f + (static_cast<float>(inLayer / perSide) + 0.5f) * slot + random.between(-0.15f, 0.15f)};
                place.scale = {size * 2.0f, size * 2.0f, size * 2.0f};
                scene.create("Body").setMesh(cube, materials_[static_cast<size_t>(random.next()) % materials_.size()]).setCollider({}).setRigidBody({.type = Lens::BodyType::Dynamic}).transform() = place;
            }
        }

        // Fountains of additive sparks over the arena, together `particles_` alive at once (each emitter holds at most 100,000: a lifetime of 2 seconds, so a rate of half what it holds).
        void makeParticles()
        {
            int left = std::min(particles_, 1000000);
            for (int i = 0; left > 0; ++i) {
                const int mine = std::min(left, static_cast<int>(Lens::maxParticlesPerEmitter));
                left -= mine;
                Lens::ParticleEmitter emitter;
                emitter.maxParticles = static_cast<uint32_t>(mine);
                emitter.lifetimeMin = 1.5f;
                emitter.lifetimeMax = 2.5f;
                emitter.rate = static_cast<float>(mine) / 2.0f;
                emitter.speedMin = 4.0f;
                emitter.speedMax = 9.0f;
                emitter.spread = 35.0f;
                emitter.acceleration = {0.0f, -9.0f, 0.0f};
                emitter.sizeStart = 0.15f;
                emitter.sizeEnd = 0.03f;
                emitter.colorStart = {2.0f, 1.2f, 0.4f, 0.8f};
                emitter.colorEnd = {0.5f, 0.1f, 0.0f, 0.0f};
                emitter.seed = static_cast<uint32_t>(i + 1);
                const float angle = static_cast<float>(i) * 2.4f;
                const Lens::EntityId entity = engine_->scene().create("Fountain").setParticleEmitter(emitter);
                engine_->scene().transform(entity).position = {std::cos(angle) * 4.0f, 0.5f, std::sin(angle) * 4.0f};
            }
        }

        // The camera goes round the whole scene, looking at its middle.
        void placeCamera()
        {
            const float angle = static_cast<float>(engine_->time()) * 0.15f; // by the clock: the same speed at any framerate
            const float radius = extent_ * 0.8f;
            Lens::Transform& place = engine_->scene().transform(camera_);
            place.position = {std::cos(angle) * radius, extent_ * 0.35f + 6.0f, std::sin(angle) * radius};
            place.rotation = Lens::Quat::lookRotation(Lens::Vec3{0.0f, 2.0f, 0.0f} - place.position);
        }

        Lens::Engine* engine_{nullptr};
        int cubes_{1000};
        int lights_{16};
        int bodies_{200};
        int particles_{0};
        int seed_{1};
        bool sky_{true};
        float extent_{20.0f};
        Lens::EntityId camera_{};
        std::vector<Lens::MaterialHandle> materials_;
        std::vector<Lens::EntityId> cubeIds_;
        std::vector<Lens::EntityId> lightIds_;
    };

} // namespace

LENS_GAME(StressGame);
