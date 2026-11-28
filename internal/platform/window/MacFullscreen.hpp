#pragma once

#include <GLFW/glfw3.h>
#include <functional>
#include <memory>

namespace Lens::Internal {

    // The native full screen of macOS (what the green button of a window does): the window gets its own Space and keeps the display's own
    // resolution, so a Retina screen stays sharp. Exclusive fullscreen through GLFW switches the display to a lower resolution instead.
    // Only built on macOS; the one place that knows about Cocoa.
    class MacFullscreen {
    public:
        // `changed(true)` is called when the window has entered full screen and `changed(false)` when it has left it, whoever asked for it:
        // the game through request(), or the player through the green button or the keyboard. Called from pollEvents on the main thread.
        MacFullscreen(GLFWwindow* window, std::function<void(bool entered)> changed);
        ~MacFullscreen();
        MacFullscreen(const MacFullscreen&) = delete;
        MacFullscreen& operator=(const MacFullscreen&) = delete;

        // Starts entering or leaving full screen, unless the window is in that state already. macOS animates it, so it is not done on return:
        // `changed` is called when it is. Returns whether a change was started (false: already in that state, `changed` will not be called).
        bool request(bool fullscreen);
        [[nodiscard]] bool active() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };

} // Lens::Internal
