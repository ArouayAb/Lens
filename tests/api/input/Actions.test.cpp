// Tests of the public API: actions, the names the game gives to what the player can do, and the keys and buttons that do them. Written as a user of Lens
// would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <lens/lens.hpp>
#include <string>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    // An engine with a settings file, as a game that remembers its player's choices has.
    Ptr<Engine> engineWithSettings(const std::filesystem::path& file)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.clock.fixed = true;
        const std::string path = file.string();
        config.settingsFile = path.c_str();
        return Engine::create(config);
    }

    void frame(Engine& engine)
    {
        REQUIRE(engine.beginFrame());
        engine.endFrame();
    }

    // Reads what an action says while the entities run, as a game's own code would.
    class Reader final : public Entity {
    public:
        Reader(ActionHandle action, float* value, bool* pressed) : action_(action), value_(value), pressed_(pressed) {}
        void onUpdate() override
        {
            *value_ = actions().value(action_);
            *pressed_ = actions().wasPressed(action_);
        }

    private:
        ActionHandle action_;
        float* value_;
        bool* pressed_;
    };

} // namespace

TEST_CASE("an action is defined with defaults and answers from the keys, the mouse and the gamepad")
{
    auto engine = makeNullEngine();
    Actions& actions = engine->actions();
    const ActionHandle jump = actions.define("jump", ActionKind::Button, "Jump", {Key::Space, GamepadButton::A});
    const ActionHandle moveX = actions.define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}, {Key::A, -1.0f}, {GamepadAxis::LeftX, +1.0f}});
    REQUIRE(jump.valid());
    REQUIRE(moveX.valid());
    CHECK(actions.find("jump") == jump);
    CHECK(actions.count() == 2);

    engine->inputSink().keyEvent(Key::Space, true);
    engine->inputSink().keyEvent(Key::A, true);
    REQUIRE(engine->beginFrame()); // the actions are worked out at the start of the frame
    CHECK(actions.isDown(jump));
    CHECK(actions.wasPressed(jump));
    CHECK(actions.value(moveX) == -1.0f);
    engine->endFrame();

    REQUIRE(engine->beginFrame());
    CHECK(actions.isDown(jump));
    CHECK_FALSE(actions.wasPressed(jump));
    engine->inputSink().keyEvent(Key::Space, false);
    engine->endFrame();
    REQUIRE(engine->beginFrame());
    CHECK_FALSE(actions.isDown(jump));
    CHECK(actions.wasReleased(jump));
    engine->endFrame();

    engine->inputSink().gamepadAxisEvent(0, GamepadAxis::LeftX, 1.0f);
    engine->inputSink().keyEvent(Key::A, false);
    REQUIRE(engine->beginFrame());
    CHECK(actions.value(moveX) == doctest::Approx(1.0f));
}

TEST_CASE("an entity reads the actions from its own hooks, in the frame the input came")
{
    auto engine = makeNullEngine();
    const ActionHandle fire = engine->actions().define("fire", ActionKind::Button, "Fire", {MouseButton::Left});
    float value = -1.0f;
    bool pressed = false;
    engine->scene().spawn<Reader>("Reader", fire, &value, &pressed);

    engine->inputSink().mouseButtonEvent(MouseButton::Left, true);
    REQUIRE(engine->beginFrame());
    CHECK(value == 1.0f);
    CHECK(pressed);
}

TEST_CASE("defining a name twice gives one action, a name of the other kind is refused with a reason, and an empty name too")
{
    auto engine = makeNullEngine();
    Actions& actions = engine->actions();
    const ActionHandle first = actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    CHECK(actions.define("jump", ActionKind::Button, "Jump", {Key::Enter}) == first);
    CHECK(actions.count() == 1);
    CHECK_FALSE(actions.define("jump", ActionKind::Axis, "Jump", {Key::Space}).valid());
    CHECK(std::string(lastError()).find("other kind") != std::string::npos);
    CHECK_FALSE(actions.define("", ActionKind::Button, "Nothing", {Key::A}).valid());
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("the mouse sensitivity and the inversion of its up and down are settings that change what the mouse gives")
{
    auto engine = makeNullEngine();
    const ActionHandle lookY = engine->actions().define("look_y", ActionKind::Axis, "Look", {{MouseAxis::MoveY, 1.0f}});
    InputSink& sink = engine->inputSink();

    sink.cursorEvent(10.0, 10.0);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    sink.cursorEvent(10.0, 14.0);
    REQUIRE(engine->beginFrame());
    CHECK(engine->actions().value(lookY) == doctest::Approx(4.0f));
    engine->endFrame();

    EngineSettings settings = engine->settings();
    settings.input.mouseSensitivity = 2.5f;
    settings.input.invertY = true;
    engine->applySettings(settings);
    sink.cursorEvent(10.0, 18.0);
    REQUIRE(engine->beginFrame());
    CHECK(engine->actions().value(lookY) == doctest::Approx(-10.0f)); // 4 down, 2.5 times as much, turned over
}

TEST_CASE("the player rebinds an action: the next key pressed takes its place, and the choice is a binding the menu can show")
{
    auto engine = makeNullEngine();
    Actions& actions = engine->actions();
    const ActionHandle jump = actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    CHECK(std::string(actions.bindingName(jump, 0)) == "Space");

    REQUIRE(actions.startRebind(jump, 0));
    CHECK(actions.rebinding());
    frame(*engine); // nothing pressed yet
    CHECK(actions.rebinding());
    engine->inputSink().keyEvent(Key::J, true);
    REQUIRE(engine->beginFrame());
    CHECK_FALSE(actions.rebinding());
    CHECK_FALSE(actions.wasPressed(jump)); // the press that chose is not a jump
    CHECK(std::string(actions.bindingName(jump, 0)) == "J");
    engine->endFrame();
    engine->inputSink().keyEvent(Key::J, false);
    engine->endFrame();

    engine->inputSink().keyEvent(Key::J, true);
    REQUIRE(engine->beginFrame());
    CHECK(actions.wasPressed(jump));
    engine->endFrame();

    CHECK(actions.resetBindings(jump));
    CHECK(std::string(actions.bindingName(jump, 0)) == "Space");
}

TEST_CASE("the bindings the player chose are saved with the settings and are there the next time, even before the game defines its actions")
{
    const std::filesystem::path file = std::filesystem::temp_directory_path() / uniqueName("lens_api_bindings.json");
    {
        auto engine = engineWithSettings(file);
        Actions& actions = engine->actions();
        const ActionHandle jump = actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
        actions.define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}, {Key::A, -1.0f}});
        const InputSource mine[] = {InputSource(Key::J), InputSource(GamepadButton::B)};
        REQUIRE(actions.setBindings(jump, mine, 2));
        EngineSettings settings = engine->settings();
        settings.input.mouseSensitivity = 3.0f;
        engine->applySettings(settings);
        REQUIRE(engine->saveSettings());
    }
    {
        // A new run: the engine reads the file when it starts, the game defines its actions a little later.
        auto engine = engineWithSettings(file);
        CHECK(engine->settings().input.mouseSensitivity == doctest::Approx(3.0f));
        Actions& actions = engine->actions();
        const ActionHandle jump = actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
        const ActionHandle moveX = actions.define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}, {Key::A, -1.0f}});
        REQUIRE(actions.bindingCount(jump) == 2);
        CHECK(actions.binding(jump, 0) == InputSource(Key::J));
        CHECK(actions.binding(jump, 1) == InputSource(GamepadButton::B));
        CHECK(actions.binding(moveX, 0) == InputSource(Key::D, +1.0f)); // the player left this one alone: the game's own

        // Loading the file again, later, puts the player's choice back after the game has changed things.
        REQUIRE(actions.resetBindings(jump));
        CHECK(actions.binding(jump, 0) == InputSource(Key::Space));
        CHECK(engine->loadSettings().applied);
        CHECK(actions.binding(jump, 0) == InputSource(Key::J));
    }
    std::filesystem::remove(file);
}

TEST_CASE("bindings that make no sense in a settings file are ignored, and the game's defaults stay")
{
    const auto file = writeTempFile("lens_api_bad_bindings.json", R"({ "input": { "bindings": { "jump": ["key:Nonsense", 7], "move_x": "key:A" } } })");
    auto engine = engineWithSettings(file);
    const ActionHandle jump = engine->actions().define("jump", ActionKind::Button, "Jump", {Key::Space});
    // The entries that name nothing are skipped; what is left of them is no bindings (the file did say something about "jump").
    CHECK(engine->actions().bindingCount(jump) == 0);
    const ActionHandle move = engine->actions().define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}});
    CHECK(engine->actions().binding(move, 0) == InputSource(Key::D, +1.0f)); // not a list: ignored
    std::filesystem::remove(file);
}
