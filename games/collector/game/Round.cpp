#include "Round.hpp"

#include <algorithm>
#include "Collision.hpp"
#include "Hud.hpp"

namespace Collector {

    namespace {

        // Frames can take very long (a window being dragged); do not let the rules jump with them.
        constexpr float longestFrame = 0.1f;

        // How fast the player flashes while protected, in flashes per second.
        constexpr float flashRate = 8.0f;

    } // namespace

    Round::Round(Lens::Engine& engine, const RoundConfig& config) :
        engine_(engine),
        config_(config),
        seed_(config.seed),
        palette_(Palette::create(engine.assets(), config.assetDir)),
        rules_(config.rules),
        world_(engine, palette_),
        settingsKeys_(engine)
    {
        // Tell the engine what the controls are. It shows them in the window title and the overlay, but only while the developer tools
        // are enabled (the game does not have to check).
        const Lens::ControlHint hints[] = {
            {"W A S D", "move"}, {"R", "new round"}, {"Esc", "quit"},
            {"3", "vsync"}, {"4", "window mode"}, {"5", "anisotropy"}, {"6", "overlay size"}, {"7", "msaa"}, {"1", "shadows"}, {"2", "hdr"}, {"F6", "environment"}, {"8", "exposure"}, {"0", "tone mapping"}, {"9", "debug shapes"}, {"F5", "save settings"}, {"F9", "load settings"},
        };
        engine_.setControlHints(hints);

        world_.build(generateLevel(config_.level, seed_));
        showState();
    }

    void Round::restart()
    {
        ++seed_;
        rules_.restart();
        world_.build(generateLevel(config_.level, seed_));
        showState();
    }

    void Round::update(float deltaTime)
    {
        handleKeys();
        if (!rules_.isPlaying()) {
            showState();
            drawDebugShapes();
            return;
        }

        rules_.tick(std::min(deltaTime, longestFrame));
        collectCoins();
        checkHazards();
        showState();
        drawDebugShapes();
    }

    void Round::handleKeys()
    {
        const Lens::Input& input = engine_.input();
        if (input.wasPressed(Lens::Key::Escape)) {
            engine_.requestQuit();
        }
        if (input.wasPressed(Lens::Key::R)) {
            restart();
        }
        if (std::string notice = settingsKeys_.update(); !notice.empty()) {
            notice_ = std::move(notice);
        }
    }

    // What the game thinks is solid, drawn over the world while the developer tools are on (key 9 shows and hides it): the circles that
    // decide whether the player touches a coin or a hazard, and the bounds of the arena. This is what Engine::debug() is for.
    void Round::drawDebugShapes()
    {
        Lens::DebugDraw& debug = engine_.debug();
        if (!debug.enabled()) {
            return;
        }
        constexpr float height = 0.03f; // just above the floor
        const auto ring = [&](Lens::EntityId entity, float radius, const Lens::Color& color) {
            const Lens::Vec2 at = world_.groundPositionOf(entity);
            debug.circle({at.x, height, at.y}, radius, {0.0f, 1.0f, 0.0f}, color);
        };
        ring(world_.player(), World::playerRadius, Lens::Color::fromHex(0x2EC4B6));
        for (const Lens::EntityId coin : world_.coins()) ring(coin, World::coinRadius, Lens::Color::fromHex(0xFFC93C));
        for (const Lens::EntityId hazard : world_.hazards()) ring(hazard, World::hazardRadius, Lens::Color::fromHex(0xE63946));

        const float limit = config_.level.halfExtent;
        debug.boxBetween({-limit, 0.0f, -limit}, {limit, 0.02f, limit}, Lens::Color::fromHex(0x8899AA));
    }

    void Round::collectCoins()
    {
        const Circle player{world_.groundPositionOf(world_.player()), World::playerRadius};

        // Walk backwards so removing a coin does not disturb the ones still to be checked.
        const std::vector<Lens::EntityId>& coins = world_.coins();
        for (size_t i = coins.size(); i-- > 0;) {
            const Circle coin{world_.groundPositionOf(coins[i]), World::coinRadius};
            if (overlaps(player, coin) && rules_.collectCoin()) {
                world_.removeCoin(i);
            }
        }
    }

    void Round::checkHazards()
    {
        const Circle player{world_.groundPositionOf(world_.player()), World::playerRadius};
        for (const Lens::EntityId hazard : world_.hazards()) {
            const Circle other{world_.groundPositionOf(hazard), World::hazardRadius};
            // Rules::hit() says no while the player is protected, so touching a hazard for several frames costs one life.
            if (overlaps(player, other) && rules_.hit()) {
                break;
            }
        }
    }

    void Round::showState()
    {
        // The player's colour shows the state of the round.
        switch (rules_.phase()) {
            case Phase::Won: world_.setPlayerMaterial(palette_.playerWon); break;
            case Phase::Lost: world_.setPlayerMaterial(palette_.playerLost); break;
            case Phase::Playing: {
                const bool flashOn = rules_.invulnerable() && (static_cast<int>(rules_.elapsed() * flashRate) % 2) == 0;
                world_.setPlayerMaterial(flashOn ? palette_.playerHit : palette_.player);
                break;
            }
        }
        world_.setPlayerControlled(rules_.isPlaying());

        // The status text only changes a few times a second; set the title only when it did.
        std::string status = formatStatus(rules_);
        if (status != status_) {
            status_ = std::move(status);
            if (Lens::Window* window = engine_.window()) {
                window->setTitle(status_.c_str());
            }
        }
    }

} // Collector
