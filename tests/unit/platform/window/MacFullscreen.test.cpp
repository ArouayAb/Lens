// Tests of MacFullscreen: the system's own full screen on macOS. Only built there; a window that was never shown cannot really enter full
// screen, so what is checked is what does not need the animation. The whole round trip is part of the end-to-end tests (the self-tests).
#include <doctest/doctest.h>

#if defined(__APPLE__)

#include "platform/input/InputImpl.hpp"
#include "platform/window/MacFullscreen.hpp"
#include "fixtures/HiddenWindow.hpp"

using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("a window is not in full screen when it opens, and leaving full screen then starts nothing")
{
    InputImpl input;
    auto window = makeHiddenWindow(input);
    if (!window) {
        MESSAGE("No display to open a window on, test skipped");
        return;
    }
    int changes = 0;
    MacFullscreen fullscreen(window->handle(), [&](bool) { ++changes; });
    CHECK_FALSE(fullscreen.active());
    CHECK_FALSE(fullscreen.request(false)); // already out: nothing to do, and no notification will come
    window->pollEvents();
    CHECK(changes == 0);
}

#endif
