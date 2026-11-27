#include "Round.hpp"

#include <algorithm>
#include "Hud.hpp"

namespace Collector {

    namespace {

        // Frames can take very long (a window being dragged); do not let the rules jump with them.
        constexpr float longestFrame = 0.1f;
        constexpr float noticeSeconds = 3.0f; // how long the sentence about a settings key stays on the screen

        // How fast the player flashes while protected, in flashes per second.
        constexpr float flashRate = 8.0f;

        // The music sits under the sounds of the game.
        constexpr float musicVolume = 0.35f;

    } // namespace

    Round::Round(Lens::Engine& engine, const RoundConfig& config) :
        engine_(engine),
        config_(config),
        seed_(config.seed),
        palette_(Palette::create(engine.assets(), config.assetDir)),
        rules_(config.rules),
        controls_(defineControls(engine.actions())),
        sounds_(Sounds::create(engine.assets(), config.assetDir)),
        world_(engine, palette_, sounds_),
        settingsKeys_(engine)
    {
        // Tell the engine what the settings keys are. The controls of the player come from the actions (see Controls). The engine shows both in the window
        // title and the overlay, but only while the developer tools are enabled (the game does not have to check).
        const Lens::ControlHint hints[] = {
            {"3", "vsync"}, {"4", "window mode"}, {"5", "anisotropy"}, {"6", "overlay size"}, {"7", "msaa"}, {"1", "shadows"}, {"2", "hdr"}, {"F6", "environment"}, {"8", "exposure"}, {"0", "tone mapping"}, {"9", "debug shapes"}, {"F4", "ambient occlusion"}, {"F2", "global illumination"}, {"F8", "temporal aa"}, {"F10", "motion blur"}, {"F11", "reflections"}, {"F12", "fog"}, {"F7", "volume"}, {"F5", "save settings"}, {"F9", "load settings"},
        };
        engine_.setControlHints(hints);

        world_.build(generateLevel(config_.level, seed_));
        showState();
        if (sounds_.available()) {
            engine_.audio().playMusic(sounds_.music, {.volume = musicVolume, .fadeSeconds = 2.0f}); // loops
        }
    }

    void Round::restart()
    {
        ++seed_;
        rules_.restart();
        lastPhase_ = Phase::Playing;
        world_.build(generateLevel(config_.level, seed_));
        showState();
    }

    void Round::update(float deltaTime)
    {
        handleKeys();
        if (!rules_.isPlaying()) {
            showState();
            drawDebugShapes();
            drawHud(deltaTime);
            return;
        }

        rules_.tick(std::min(deltaTime, longestFrame));
        collectCoins();
        checkHazards();
        playEndSounds();
        showState();
        drawDebugShapes();
        drawHud(deltaTime);
    }

    void Round::drawHud(float deltaTime)
    {
        Lens::Canvas& canvas = engine_.canvas();
        const HudLayout hud = layoutHud(rules_, canvas.size());
        for (const HudRect& rect : hud.rects) canvas.rect(rect.area, rect.color);
        for (const HudText& text : hud.texts) canvas.text(text.position, text.text, text.style);

        noticeLeft_ -= deltaTime;
        if (noticeLeft_ > 0.0f && !shownNotice_.empty()) {
            const HudText notice = layoutNotice(shownNotice_, canvas.size());
            canvas.text(notice.position, notice.text, notice.style);
        }
    }

    void Round::handleKeys()
    {
        const Lens::Actions& actions = engine_.actions();
        if (actions.wasPressed(controls_.quit)) {
            engine_.requestQuit();
        }
        if (actions.wasPressed(controls_.restart)) {
            restart();
        }
        if (std::string notice = settingsKeys_.update(); !notice.empty()) {
            shownNotice_ = notice;
            noticeLeft_ = noticeSeconds;
            notice_ = std::move(notice);
        }
    }

    // What the game thinks is solid is drawn by the engine, as the colliders of the entities, while the developer tools are on (key 9 shows and hides it). The game
    // adds the bounds of the arena. This is what Engine::debug() is for.
    void Round::drawDebugShapes()
    {
        Lens::DebugDraw& debug = engine_.debug();
        if (!debug.enabled()) {
            return;
        }
        const float limit = config_.level.halfExtent;
        debug.boxBetween({-limit, 0.0f, -limit}, {limit, 0.02f, limit}, Lens::Color::fromHex(0x8899AA));
    }

    void Round::collectCoins()
    {
        // Walk backwards so removing a coin does not disturb the ones still to be checked.
        const Lens::Physics& physics = engine_.physics();
        const std::vector<Lens::EntityId>& coins = world_.coins();
        for (size_t i = coins.size(); i-- > 0;) {
            if (physics.overlaps(world_.player(), coins[i]) && rules_.collectCoin()) {
                world_.removeCoin(i);
                Sounds::play(engine_.audio(), sounds_.coin);
            }
        }
    }

    void Round::checkHazards()
    {
        const Lens::Physics& physics = engine_.physics();
        for (const Lens::EntityId hazard : world_.hazards()) {
            // Rules::hit() says no while the player is protected, so touching a hazard for several frames costs one life.
            if (physics.overlaps(world_.player(), hazard) && rules_.hit()) {
                Sounds::play(engine_.audio(), sounds_.hit);
                break;
            }
        }
    }

    // The round ends with a sound: the jingle of winning, or of losing, once.
    void Round::playEndSounds()
    {
        if (rules_.phase() == lastPhase_) {
            return;
        }
        lastPhase_ = rules_.phase();
        if (lastPhase_ == Phase::Won) {
            Sounds::play(engine_.audio(), sounds_.win);
        } else if (lastPhase_ == Phase::Lost) {
            Sounds::play(engine_.audio(), sounds_.lose);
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

        status_ = formatStatus(rules_); // for the console and tests; the player reads the HUD
    }

} // Collector
