#pragma once

#include <string>

namespace Lens::Internal {

    // What the developer tools need from a window: the title (the game's own, and what the engine adds after it) and the screen density.
    // GlfwWindow is one; a test can be another, so the tools are tested without a display.
    class DeveloperWindow {
    public:
        virtual void setTitle(const char* title) = 0;
        // What the engine adds after the title the game sets (the list of controls). Empty for nothing.
        virtual void setTitleSuffix(std::string suffix) = 0;
        [[nodiscard]] virtual float contentScale() const = 0;

    protected:
        ~DeveloperWindow() = default;
    };

} // Lens::Internal
