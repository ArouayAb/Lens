#include <lens/lens.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "player.hpp"

namespace {

    constexpr int coinCount = 8;
    constexpr float arenaHalfSize = 8.5f;   // coins are placed inside the walls
    constexpr double timeLimit = 30.0;      // seconds to collect them all
    constexpr float playerRadius = 0.5f;

} // namespace

// The rules and the screen of Coin Dash. Everything that belongs to no single entity is here.
class CoinDashGame final : public Lens::Game {
public:
    // "--seed 7" makes the coins land in the same places every time.
    size_t onOption(const char* const* arguments, size_t count) override
    {
        if (std::string(arguments[0]) == "--seed" && count >= 2) {
            seed_ = static_cast<unsigned>(std::atoi(arguments[1]));
            return 2;   // the option and its value
        }
        return 0;       // not ours
    }
    [[nodiscard]] const char* usage() const override { return "  --seed N            where the coins land (default: different every time)\n"; }

    void onStart(Lens::Engine& engine, const Lens::GameInfo&) override
    {
        engine_ = &engine;
        random_.seed(seed_ != 0 ? seed_ : std::random_device{}());

        defineActions();
        makeAssets();
        startRound();
    }

    void onUpdate(double deltaTime) override
    {
        Lens::Actions& actions = engine_->actions();
        if (actions.wasPressed(quit_)) engine_->requestQuit();
        if (actions.wasPressed(restart_)) startRound();

        Lens::Scene& scene = engine_->scene();
        const Player* player = scene.get<Player>(player_);
        if (player != nullptr && state_ == State::Playing) {
            elapsed_ += deltaTime;
            if (player->coins() > coinsSeen_) {        // a coin was collected since the last frame
                coinsSeen_ = player->coins();
                engine_->audio().play(beep_);
            }
            if (coinsSeen_ >= coinCount) state_ = State::Won;
            else if (elapsed_ >= timeLimit) state_ = State::Lost;
        }
        drawHud();
        drawColliders();
    }

private:
    enum class State { Playing, Won, Lost };

    void defineActions()
    {
        Lens::Actions& actions = engine_->actions();
        moveX_ = actions.define("move_x", Lens::ActionKind::Axis, "move sideways",
                                {{Lens::Key::D, +1}, {Lens::Key::A, -1}, {Lens::Key::Right, +1}, {Lens::Key::Left, -1}, {Lens::GamepadAxis::LeftX, +1}});
        moveY_ = actions.define("move_y", Lens::ActionKind::Axis, "move up and down the screen",
                                {{Lens::Key::S, +1}, {Lens::Key::W, -1}, {Lens::Key::Down, +1}, {Lens::Key::Up, -1}, {Lens::GamepadAxis::LeftY, +1}});
        restart_ = actions.define("restart", Lens::ActionKind::Button, "new round", {Lens::Key::R, Lens::GamepadButton::Y});
        quit_ = actions.define("quit", Lens::ActionKind::Button, "quit", {Lens::Key::Escape, Lens::GamepadButton::Back});
    }

    void makeAssets()
    {
        Lens::Assets& assets = engine_->assets();

        ballMesh_ = assets.createMesh(Lens::makeSphere(playerRadius), "ball");

        Lens::MaterialDesc ball;
        ball.baseColor = Lens::Color::fromHex(0x3070E0).toLinear();   // a colour from a hex code is sRGB; materials want linear light
        ball.roughness = 0.3f;
        ballMaterial_ = assets.createMaterial(ball, "ball");

        Lens::MaterialDesc coin;
        coin.baseColor = Lens::Color::fromHex(0xF0B020).toLinear();
        coin.metallic = 1.0f;
        coin.roughness = 0.25f;
        coin.emissive = Lens::Color{0.3f, 0.2f, 0.0f};                // a little glow of its own
        coinMaterial_ = assets.createMaterial(coin, "coin");

        // A sound made from numbers, so the tutorial needs no sound file: a short rising two-note beep.
        constexpr uint32_t sampleRate = 44100;
        std::vector<float> samples(sampleRate / 6);
        for (size_t i = 0; i < samples.size(); ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
            const float frequency = i < samples.size() / 2 ? 880.0f : 1320.0f;
            const float fade = 1.0f - static_cast<float>(i) / static_cast<float>(samples.size());
            samples[i] = 0.25f * fade * std::sin(2.0f * Lens::pi * frequency * t);
        }
        beep_ = assets.createSound(1, sampleRate, samples.data(), samples.size(), "beep");
    }

    // (Re)builds the round: the player in the middle, the coins in random places.
    void startRound()
    {
        Lens::Scene& scene = engine_->scene();

        // Remove what the last round left. Game hooks run after the entities, so destroying at once is safe here.
        if (scene.exists(player_)) scene.destroy(player_);
        for (const Lens::EntityId coin : coins_) {
            if (scene.exists(coin)) scene.destroy(coin);
        }
        coins_.clear();

        Player& player = scene.spawn<Player>("Player", moveX_, moveY_, 6.0f);   // the arguments after the name go to Player's constructor
        player_ = player.id();
        scene.setMesh(player_, ballMesh_, ballMaterial_);
        scene.setCollider(player_, Lens::Collider{.shape = Lens::ColliderShape::Sphere, .size = {playerRadius, 0.0f, 0.0f}});
        player.transform().position = {0.0f, playerRadius + 0.1f, 0.0f};        // a hair above the floor, so it does not rub on it

        std::uniform_real_distribution<float> place(-arenaHalfSize, arenaHalfSize);
        while (static_cast<int>(coins_.size()) < coinCount) {
            const Lens::Vec3 position{place(random_), 0.6f, place(random_)};
            if (length(position - player.transform().position) < 2.5f) continue;   // not on top of the player

            const Lens::EntityId coin = scene.spawnType("Coin", "Coin");           // the type registered by LENS_ENTITY in coin.cpp
            scene.setMesh(coin, engine_->assets().cube(), coinMaterial_);
            scene.setCollider(coin, Lens::Collider{.shape = Lens::ColliderShape::Sphere, .size = {1.2f, 0.0f, 0.0f}, .trigger = true});
            scene.transform(coin).position = position;
            scene.transform(coin).scale = {0.5f, 0.5f, 0.1f};                      // a flat slab that turns: a coin
            coins_.push_back(coin);
        }

        state_ = State::Playing;
        elapsed_ = 0.0;
        coinsSeen_ = 0;
    }

    // The engine does not draw colliders by itself. With --devtools this does, using the engine's debug drawing (green: solid, yellow: triggers).
    void drawColliders()
    {
        Lens::DebugDraw& debug = engine_->debug();
        if (!debug.enabled()) return;   // the developer tools are off: do not even do the work

        Lens::Scene& scene = engine_->scene();
        scene.forEach([&](Lens::EntityId entity) {
            const Lens::Collider* collider = scene.component<Lens::Collider>(entity);
            if (collider == nullptr) return;

            const Lens::Transform world = scene.worldTransform(entity);
            const Lens::Color color = collider->trigger ? Lens::Color::yellow() : Lens::Color::green();
            const Lens::Vec3 centre = world.position + world.rotation * (collider->offset * world.scale);

            if (collider->shape == Lens::ColliderShape::Box) {
                Lens::Transform box = world;
                box.position = centre;
                debug.box(box, collider->size, color);                          // halfExtents are scaled by the transform's scale
            } else if (collider->shape == Lens::ColliderShape::Sphere) {
                const float largest = std::max({world.scale.x, world.scale.y, world.scale.z});   // a sphere takes the largest scale
                debug.sphere(centre, collider->size.x * largest, color);
            }
        });
    }

    void drawHud()
    {
        Lens::Canvas& ui = engine_->canvas();
        const int collected = coinsSeen_;
        const double left = std::max(0.0, timeLimit - elapsed_);

        char line[64];
        ui.rect({16, 16, 240, 76}, Lens::Color::black().withAlpha(0.5f));
        std::snprintf(line, sizeof line, "Coins %d/%d", collected, coinCount);
        ui.text({28, 22}, line, {.size = 28, .color = Lens::Color::fromHex(0xF0B020)});
        std::snprintf(line, sizeof line, "Time %4.1f", left);
        ui.text({28, 54}, line, {.size = 28, .color = left < 8.0 ? Lens::Color::red() : Lens::Color::white()});

        if (state_ == State::Playing) return;

        const char* title = state_ == State::Won ? "YOU WIN!" : "TIME IS UP";
        const char* hint = "R: play again   Esc: quit";
        const Lens::TextStyle big{.size = 72, .align = Lens::TextAlign::Center};
        const Lens::TextStyle small{.size = 28, .align = Lens::TextAlign::Center};
        const Lens::Vec2 middle{ui.size().width / 2, ui.size().height / 2};
        const Lens::Size room = ui.measure(title, big);
        ui.rect({middle.x - room.width / 2 - 30, middle.y - 50, room.width + 60, 170}, Lens::Color::black().withAlpha(0.6f));
        ui.text({middle.x, middle.y - 40}, title, big);
        ui.text({middle.x, middle.y + 60}, hint, small);
    }

    Lens::Engine* engine_{nullptr};
    std::mt19937 random_;
    unsigned seed_{0};

    Lens::ActionHandle moveX_, moveY_, restart_, quit_;
    Lens::MeshHandle ballMesh_;
    Lens::MaterialHandle ballMaterial_, coinMaterial_;
    Lens::SoundHandle beep_;

    Lens::EntityId player_;
    std::vector<Lens::EntityId> coins_;
    State state_{State::Playing};
    double elapsed_{0.0};
    int coinsSeen_{0};
};
LENS_GAME(CoinDashGame);
