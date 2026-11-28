// Tests of WindowModes: which mode a window is in and how it gets from one to another, followed with a window system that only records what it is told. No
// screen is needed, so the transitions that macOS makes asynchronous (a key pressed during the system's animation, the green button) are tested too.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include "platform/window/WindowModes.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    class FakeSystem final : public WindowSystem {
    public:
        bool hasScreen() const override { return screen; }
        WindowGeometry geometry() const override { return current; }
        void makeWindowed(const WindowGeometry& where) override { calls.push_back("windowed " + text(where)); current = where; }
        void makeBorderless() override { calls.push_back("borderless"); }
        void makeExclusiveFullscreen() override { calls.push_back("exclusive"); }
        void restoreDecorated(const WindowGeometry& where) override { calls.push_back("decorated " + text(where)); }
        bool requestNativeFullscreen(bool on) override
        {
            calls.push_back(on ? "native in" : "native out");
            return nativeStarts;
        }

        static std::string text(const WindowGeometry& g) { return std::to_string(g.x) + "," + std::to_string(g.y) + " " + std::to_string(g.width) + "x" + std::to_string(g.height); }

        bool screen{true};
        bool nativeStarts{true}; // false: the window was in that state already
        WindowGeometry current{30, 40, 800, 600};
        std::vector<std::string> calls;
    };

    constexpr bool native = true;
    constexpr bool immediate = false;

} // namespace

TEST_CASE("a window starts windowed, and asking for the mode it is in does nothing")
{
    FakeSystem system;
    WindowModes modes(system, immediate);
    CHECK(modes.mode() == WindowMode::Windowed);
    modes.setMode(WindowMode::Windowed);
    CHECK(system.calls.empty());
}

TEST_CASE("leaving the windowed mode remembers where the window was, and windowed brings it back there")
{
    FakeSystem system;
    WindowModes modes(system, immediate);

    modes.setMode(WindowMode::Borderless);
    CHECK(modes.mode() == WindowMode::Borderless);
    CHECK(modes.windowed() == WindowGeometry{30, 40, 800, 600});

    system.current = {0, 0, 3000, 2000}; // the screen size, now
    modes.setMode(WindowMode::Windowed);
    CHECK(modes.mode() == WindowMode::Windowed);
    REQUIRE(system.calls.size() == 2);
    CHECK(system.calls[0] == "borderless");
    CHECK(system.calls[1] == "windowed 30,40 800x600");
}

TEST_CASE("going from borderless to full screen and back does not forget the windowed place")
{
    FakeSystem system;
    WindowModes modes(system, immediate);
    modes.setMode(WindowMode::Borderless);
    system.current = {0, 0, 3000, 2000};
    modes.setMode(WindowMode::Fullscreen); // not from windowed: the screen-sized geometry must not replace the remembered one
    CHECK(modes.windowed() == WindowGeometry{30, 40, 800, 600});
    modes.setMode(WindowMode::Windowed);
    CHECK(system.calls.back() == "windowed 30,40 800x600");
    CHECK(system.calls[1] == "exclusive");
}

TEST_CASE("without a screen the window cannot leave the windowed mode, and stays as it is")
{
    FakeSystem system;
    system.screen = false;
    WindowModes modes(system, immediate);
    modes.setMode(WindowMode::Borderless);
    modes.setMode(WindowMode::Fullscreen);
    CHECK(modes.mode() == WindowMode::Windowed);
    CHECK(system.calls.empty());
}

TEST_CASE("a size asked for while the window is not windowed is kept for when it is")
{
    FakeSystem system;
    WindowModes modes(system, immediate);
    CHECK_FALSE(modes.rememberSize({640, 480})); // windowed: the caller resizes the window now; nothing is remembered
    CHECK(modes.windowed().width == 1280);

    modes.setMode(WindowMode::Borderless);
    CHECK(modes.rememberSize({640, 480}));
    CHECK(modes.windowed().width == 640);
    CHECK(modes.windowed().x == 30); // the place is kept
    modes.setMode(WindowMode::Windowed);
    CHECK(system.calls.back() == "windowed 30,40 640x480");
}

TEST_CASE("native full screen: entering it remembers the window and waits for the system")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);
    CHECK(modes.mode() == WindowMode::Fullscreen);
    CHECK(modes.transitioning());
    CHECK(modes.windowed() == WindowGeometry{30, 40, 800, 600});
    CHECK(system.calls == std::vector<std::string>{"native in"});

    modes.nativeFullscreenChanged(true); // the animation is over
    CHECK_FALSE(modes.transitioning());
    CHECK(system.calls.size() == 1); // nothing more to do
}

TEST_CASE("native full screen: leaving it to windowed asks the system and waits")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);
    modes.nativeFullscreenChanged(true);

    modes.setMode(WindowMode::Windowed);
    CHECK(modes.mode() == WindowMode::Windowed);
    CHECK(modes.transitioning());
    modes.nativeFullscreenChanged(false);
    CHECK_FALSE(modes.transitioning());
    CHECK(system.calls == std::vector<std::string>{"native in", "native out"});
}

TEST_CASE("native full screen: borderless is made only once the window is back from full screen")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);
    modes.nativeFullscreenChanged(true);

    modes.setMode(WindowMode::Borderless);
    CHECK(system.calls.back() == "native out"); // not borderless yet
    modes.nativeFullscreenChanged(false);
    CHECK(system.calls.back() == "borderless");
    CHECK(modes.mode() == WindowMode::Borderless);
}

TEST_CASE("native full screen: if the window was out of it already, borderless is made at once")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);
    modes.nativeFullscreenChanged(true);

    system.nativeStarts = false; // the system says: nothing to leave
    modes.setMode(WindowMode::Borderless);
    CHECK_FALSE(modes.transitioning());
    CHECK(system.calls.back() == "borderless");
}

TEST_CASE("native full screen: a borderless window gets its title bar back, where it was, before it enters full screen")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Borderless); // between windowed and borderless nothing is animated
    CHECK_FALSE(modes.transitioning());
    system.current = {0, 0, 3000, 2000};

    modes.setMode(WindowMode::Fullscreen);
    REQUIRE(system.calls.size() == 3);
    CHECK(system.calls[0] == "borderless");
    CHECK(system.calls[1] == "decorated 30,40 800x600");
    CHECK(system.calls[2] == "native in");
}

TEST_CASE("native full screen: windowed and borderless switch at once, with no system animation")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Borderless);
    modes.setMode(WindowMode::Windowed);
    CHECK(system.calls == std::vector<std::string>{"borderless", "windowed 30,40 800x600"});
    CHECK_FALSE(modes.transitioning());
}

TEST_CASE("native full screen: a different mode asked for during the animation in is carried out when it ends")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);  // the system starts animating in...
    modes.setMode(WindowMode::Windowed);    // ...and a key is pressed meanwhile
    CHECK(modes.mode() == WindowMode::Windowed);
    CHECK(system.calls.size() == 1);        // nothing is sent while the system is busy

    modes.nativeFullscreenChanged(true);    // it arrived in full screen, which is not what is wanted now
    CHECK(system.calls.back() == "native out");
    CHECK(modes.transitioning());
    modes.nativeFullscreenChanged(false);
    CHECK_FALSE(modes.transitioning());
    CHECK(modes.mode() == WindowMode::Windowed);
}

TEST_CASE("native full screen: full screen asked for again during the animation out is carried out when it ends")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);
    modes.nativeFullscreenChanged(true);
    modes.setMode(WindowMode::Windowed);    // animating out...
    modes.setMode(WindowMode::Fullscreen);  // ...and back in at once

    modes.nativeFullscreenChanged(false);
    CHECK(system.calls.back() == "native in");
    CHECK(modes.transitioning());
    modes.nativeFullscreenChanged(true);
    CHECK_FALSE(modes.transitioning());
    CHECK(modes.mode() == WindowMode::Fullscreen);
}

TEST_CASE("native full screen: a borderless window asked for during the animation out is made when it ends")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);
    modes.nativeFullscreenChanged(true);
    modes.setMode(WindowMode::Windowed);
    modes.setMode(WindowMode::Borderless);

    modes.nativeFullscreenChanged(false);
    CHECK(system.calls.back() == "borderless");
    CHECK(modes.mode() == WindowMode::Borderless);
}

TEST_CASE("native full screen: when the player uses the green button the mode follows the window")
{
    FakeSystem system;
    WindowModes modes(system, native);
    modes.nativeFullscreenChanged(true);    // nothing of ours was under way
    CHECK(modes.mode() == WindowMode::Fullscreen);
    CHECK(system.calls.empty());

    modes.nativeFullscreenChanged(false);
    CHECK(modes.mode() == WindowMode::Windowed);
    CHECK(system.calls.empty());
}

TEST_CASE("native full screen: a request the system did not start leaves no transition waiting")
{
    FakeSystem system;
    system.nativeStarts = false;
    WindowModes modes(system, native);
    modes.setMode(WindowMode::Fullscreen);
    CHECK(modes.mode() == WindowMode::Fullscreen);
    CHECK_FALSE(modes.transitioning()); // no notification will come, so nothing is waited for
}
