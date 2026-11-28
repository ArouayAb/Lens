// Tests of GlfwWindow: the Window interface on top of GLFW. They open a real window that is never shown, and skip themselves
// where there is no display.
#include <doctest/doctest.h>

#include <string>
#include "platform/window/GlfwWindow.hpp"
#include "platform/input/InputImpl.hpp"
#include "fixtures/HiddenWindow.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

#define REQUIRE_WINDOW(window)                                                  \
    if (!(window)) {                                                            \
        MESSAGE("No display to open a window on, test skipped");                \
        return;                                                                 \
    }

TEST_CASE("a window opens windowed, with the title and size it was asked for")
{
    InputImpl input;
    auto window = makeHiddenWindow(input, 400, 300);
    REQUIRE_WINDOW(window);

    CHECK(window->mode() == WindowMode::Windowed);
    CHECK(std::string(window->title()) == "test window");
    CHECK(window->size().width == 400);
    CHECK(window->size().height == 300);
    CHECK(window->framebufferSize().width >= window->size().width); // a pixel is never bigger than a point
    CHECK(window->contentScale() >= 1.0f);
    CHECK_FALSE(window->closeRequested());
    CHECK(window->handle() != nullptr);
}

TEST_CASE("the title is the game's title plus what the engine appends, and only changes when it has to")
{
    InputImpl input;
    auto window = makeHiddenWindow(input);
    REQUIRE_WINDOW(window);

    window->setTitle("Game");
    CHECK(std::string(window->title()) == "Game");
    window->setTitleSuffix("  |  [F3] overlay");
    CHECK(std::string(window->title()) == "Game  |  [F3] overlay");
    window->setTitle("Renamed"); // the game changes its title: the suffix stays
    CHECK(std::string(window->title()) == "Renamed  |  [F3] overlay");
    window->setTitleSuffix("");
    CHECK(std::string(window->title()) == "Renamed");
    window->setTitle(nullptr);
    CHECK(std::string(window->title()).empty());
}

TEST_CASE("a window can be resized while it is windowed")
{
    InputImpl input;
    auto window = makeHiddenWindow(input);
    REQUIRE_WINDOW(window);

    window->resize({500, 350});
    window->pollEvents();
    CHECK(window->size().width == 500);
    CHECK(window->size().height == 350);
}

TEST_CASE("borderless fills the screen and windowed brings the old size back, also when the size was changed in between")
{
    InputImpl input;
    auto window = makeHiddenWindow(input, 400, 300);
    REQUIRE_WINDOW(window);
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    if (monitor == nullptr || glfwGetVideoMode(monitor) == nullptr) {
        MESSAGE("No monitor, test skipped");
        return;
    }
    const GLFWvidmode* video = glfwGetVideoMode(monitor);

    window->setMode(WindowMode::Borderless);
    window->pollEvents();
    CHECK(window->mode() == WindowMode::Borderless);
    CHECK(window->size().width == video->width);
    CHECK(window->size().height == video->height);

    window->resize({640, 480}); // not now: it is the size for when the window goes back
    window->pollEvents();
    CHECK(window->size().width == video->width);

    window->setMode(WindowMode::Windowed);
    window->pollEvents();
    CHECK(window->mode() == WindowMode::Windowed);
    CHECK(window->size().width == 640);
    CHECK(window->size().height == 480);

    window->setMode(WindowMode::Windowed); // already there: nothing happens
    CHECK(window->mode() == WindowMode::Windowed);
}

TEST_CASE("closing can be requested from code, and the window says so")
{
    InputImpl input;
    auto window = makeHiddenWindow(input);
    REQUIRE_WINDOW(window);
    CHECK_FALSE(window->closeRequested());
    window->requestClose();
    CHECK(window->closeRequested());
}

TEST_CASE("the cursor can be captured for looking around, and released")
{
    InputImpl input;
    auto window = makeHiddenWindow(input);
    REQUIRE_WINDOW(window);
    window->setCursorCaptured(true);
    CHECK(glfwGetInputMode(window->handle(), GLFW_CURSOR) == GLFW_CURSOR_DISABLED);
    window->setCursorCaptured(false);
    CHECK(glfwGetInputMode(window->handle(), GLFW_CURSOR) == GLFW_CURSOR_NORMAL);
}

namespace {

    // GLFW calls the window's callbacks when the system reports an event. A test has no system to do that, so it takes the callback GLFW holds
    // and calls it itself, which is exactly what GLFW would do.
    void pressKey(GLFWwindow* window, int glfwKey, int action)
    {
        const GLFWkeyfun callback = glfwSetKeyCallback(window, nullptr);
        REQUIRE(callback != nullptr);
        callback(window, glfwKey, 0, action, 0);
        glfwSetKeyCallback(window, callback);
    }

} // namespace

TEST_CASE("keys are translated: letters, digits, function keys and the others, and unknown keys are ignored")
{
    InputImpl input;
    auto window = makeHiddenWindow(input);
    REQUIRE_WINDOW(window);

    struct Pair {
        int glfwKey;
        Key key;
    };
    const Pair pairs[] = {
        {GLFW_KEY_A, Key::A},          {GLFW_KEY_Z, Key::Z},           {GLFW_KEY_0, Key::Num0},       {GLFW_KEY_9, Key::Num9},
        {GLFW_KEY_F1, Key::F1},        {GLFW_KEY_F12, Key::F12},       {GLFW_KEY_SPACE, Key::Space},  {GLFW_KEY_ENTER, Key::Enter},
        {GLFW_KEY_ESCAPE, Key::Escape}, {GLFW_KEY_TAB, Key::Tab},      {GLFW_KEY_BACKSPACE, Key::Backspace}, {GLFW_KEY_DELETE, Key::Delete},
        {GLFW_KEY_INSERT, Key::Insert}, {GLFW_KEY_HOME, Key::Home},    {GLFW_KEY_END, Key::End},      {GLFW_KEY_PAGE_UP, Key::PageUp},
        {GLFW_KEY_PAGE_DOWN, Key::PageDown}, {GLFW_KEY_LEFT, Key::Left}, {GLFW_KEY_RIGHT, Key::Right}, {GLFW_KEY_UP, Key::Up},
        {GLFW_KEY_DOWN, Key::Down},    {GLFW_KEY_LEFT_SHIFT, Key::LeftShift}, {GLFW_KEY_RIGHT_SHIFT, Key::RightShift},
        {GLFW_KEY_LEFT_CONTROL, Key::LeftControl}, {GLFW_KEY_RIGHT_CONTROL, Key::RightControl}, {GLFW_KEY_LEFT_ALT, Key::LeftAlt},
        {GLFW_KEY_RIGHT_ALT, Key::RightAlt},
    };
    for (const Pair& pair : pairs) {
        CAPTURE(pair.glfwKey);
        pressKey(window->handle(), pair.glfwKey, GLFW_PRESS);
        CHECK(input.isDown(pair.key));
        CHECK(input.wasPressed(pair.key));
        pressKey(window->handle(), pair.glfwKey, GLFW_RELEASE);
        CHECK_FALSE(input.isDown(pair.key));
    }

    pressKey(window->handle(), GLFW_KEY_WORLD_1, GLFW_PRESS); // a key Lens has no name for
    pressKey(window->handle(), GLFW_KEY_A, GLFW_PRESS);
    pressKey(window->handle(), GLFW_KEY_A, GLFW_REPEAT);      // a repeat is not a release
    CHECK(input.isDown(Key::A));
}

TEST_CASE("mouse buttons, the cursor and the scroll wheel reach the input")
{
    InputImpl input;
    auto window = makeHiddenWindow(input);
    REQUIRE_WINDOW(window);
    GLFWwindow* handle = window->handle();

    const GLFWmousebuttonfun button = glfwSetMouseButtonCallback(handle, nullptr);
    REQUIRE(button != nullptr);
    button(handle, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
    button(handle, GLFW_MOUSE_BUTTON_MIDDLE, GLFW_PRESS, 0);
    button(handle, GLFW_MOUSE_BUTTON_4, GLFW_PRESS, 0); // not one of ours: ignored
    CHECK(input.isDown(MouseButton::Left));
    CHECK(input.isDown(MouseButton::Middle));
    CHECK_FALSE(input.isDown(MouseButton::Right));
    button(handle, GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0);
    CHECK_FALSE(input.isDown(MouseButton::Left));
    glfwSetMouseButtonCallback(handle, button);

    const GLFWcursorposfun cursor = glfwSetCursorPosCallback(handle, nullptr);
    REQUIRE(cursor != nullptr);
    cursor(handle, 10.0, 20.0);
    CHECK(input.mousePosition().x == 10.0f);
    CHECK(input.mousePosition().y == 20.0f);
    glfwSetCursorPosCallback(handle, cursor);

    const GLFWscrollfun scroll = glfwSetScrollCallback(handle, nullptr);
    REQUIRE(scroll != nullptr);
    scroll(handle, 0.0, 3.0);
    CHECK(input.scrollDelta() == 3.0f);
    glfwSetScrollCallback(handle, scroll);
}
