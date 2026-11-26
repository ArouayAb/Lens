#include "platform/GlfwWindow.hpp"
#include "util/Log.hpp"

#include <optional>
#include <stdexcept>
#include "util/Text.hpp"

namespace Lens::Internal {

    namespace {

        std::optional<Key> toKey(int glfwKey)
        {
            if (glfwKey >= GLFW_KEY_A && glfwKey <= GLFW_KEY_Z) {
                return static_cast<Key>(static_cast<int>(Key::A) + (glfwKey - GLFW_KEY_A));
            }
            if (glfwKey >= GLFW_KEY_0 && glfwKey <= GLFW_KEY_9) {
                return static_cast<Key>(static_cast<int>(Key::Num0) + (glfwKey - GLFW_KEY_0));
            }
            if (glfwKey >= GLFW_KEY_F1 && glfwKey <= GLFW_KEY_F12) {
                return static_cast<Key>(static_cast<int>(Key::F1) + (glfwKey - GLFW_KEY_F1));
            }
            switch (glfwKey) {
                case GLFW_KEY_SPACE: return Key::Space;
                case GLFW_KEY_ENTER: return Key::Enter;
                case GLFW_KEY_ESCAPE: return Key::Escape;
                case GLFW_KEY_TAB: return Key::Tab;
                case GLFW_KEY_BACKSPACE: return Key::Backspace;
                case GLFW_KEY_DELETE: return Key::Delete;
                case GLFW_KEY_INSERT: return Key::Insert;
                case GLFW_KEY_HOME: return Key::Home;
                case GLFW_KEY_END: return Key::End;
                case GLFW_KEY_PAGE_UP: return Key::PageUp;
                case GLFW_KEY_PAGE_DOWN: return Key::PageDown;
                case GLFW_KEY_LEFT: return Key::Left;
                case GLFW_KEY_RIGHT: return Key::Right;
                case GLFW_KEY_UP: return Key::Up;
                case GLFW_KEY_DOWN: return Key::Down;
                case GLFW_KEY_LEFT_SHIFT: return Key::LeftShift;
                case GLFW_KEY_RIGHT_SHIFT: return Key::RightShift;
                case GLFW_KEY_LEFT_CONTROL: return Key::LeftControl;
                case GLFW_KEY_RIGHT_CONTROL: return Key::RightControl;
                case GLFW_KEY_LEFT_ALT: return Key::LeftAlt;
                case GLFW_KEY_RIGHT_ALT: return Key::RightAlt;
                default: return std::nullopt;
            }
        }

        std::optional<MouseButton> toMouseButton(int glfwButton)
        {
            switch (glfwButton) {
                case GLFW_MOUSE_BUTTON_LEFT: return MouseButton::Left;
                case GLFW_MOUSE_BUTTON_RIGHT: return MouseButton::Right;
                case GLFW_MOUSE_BUTTON_MIDDLE: return MouseButton::Middle;
                default: return std::nullopt;
            }
        }

        InputSink& sinkOf(GLFWwindow* window)
        {
            return *static_cast<InputSink*>(glfwGetWindowUserPointer(window));
        }

    } // namespace

    namespace {

#if defined(__APPLE__)
        constexpr bool hasNativeFullscreen = true; // the system's own full screen keeps the display's resolution (see MacFullscreen)
#else
        constexpr bool hasNativeFullscreen = false;
#endif

    } // namespace

    GlfwWindow::GlfwWindow(const WindowSettings& settings, InputSink& input) : modes_(*this, hasNativeFullscreen)
    {
        if (glfwInit() != GLFW_TRUE) {
            throw std::runtime_error("Failed to initialize GLFW");
        }

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // Vulkan: do not create an OpenGL context
        glfwWindowHint(GLFW_RESIZABLE, settings.resizable ? GLFW_TRUE : GLFW_FALSE);

        window_.reset(glfwCreateWindow(settings.size.width, settings.size.height, settings.title.c_str(), nullptr, nullptr));
        if (!window_) {
            glfwTerminate();
            throw std::runtime_error("Failed to create the window");
        }

        baseTitle_ = settings.title;
        shownTitle_ = baseTitle_;
        LENS_LOG(info, "Window \"{}\" created, {}x{}", settings.title, settings.size.width, settings.size.height);

        // GLFW calls back into C functions; the user pointer lets them find the input of this window.
        glfwSetWindowUserPointer(window_.get(), &input);
        glfwSetKeyCallback(window_.get(), [](GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
            if (const auto mapped = toKey(key)) {
                sinkOf(window).keyEvent(*mapped, action != GLFW_RELEASE);
            }
        });
        glfwSetMouseButtonCallback(window_.get(), [](GLFWwindow* window, int button, int action, int /*mods*/) {
            if (const auto mapped = toMouseButton(button)) {
                sinkOf(window).mouseButtonEvent(*mapped, action != GLFW_RELEASE);
            }
        });
        glfwSetCursorPosCallback(window_.get(), [](GLFWwindow* window, double x, double y) {
            sinkOf(window).cursorEvent(x, y);
        });
        glfwSetScrollCallback(window_.get(), [](GLFWwindow* window, double /*x*/, double y) {
            sinkOf(window).scrollEvent(y);
        });
    }

    GlfwWindow::~GlfwWindow()
    {
        window_.reset(); // destroy the window while GLFW is still initialized
        glfwTerminate();
    }

    void GlfwWindow::pollEvents()
    {
        glfwPollEvents();
    }

    SizeI GlfwWindow::size() const
    {
        int width = 0;
        int height = 0;
        glfwGetWindowSize(window_.get(), &width, &height);
        return SizeI{width, height};
    }

    SizeI GlfwWindow::framebufferSize() const
    {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_.get(), &width, &height);
        return SizeI{width, height};
    }

    float GlfwWindow::contentScale() const
    {
        const SizeI window = size();
        const SizeI framebuffer = framebufferSize();
        // The ratio of the two sizes (not the monitor's setting): it is what the drawable area really is.
        return window.width > 0 && framebuffer.width > 0 ? static_cast<float>(framebuffer.width) / static_cast<float>(window.width) : 1.0f;
    }

    void GlfwWindow::setTitle(const char* title)
    {
        baseTitle_ = textOf(title);
        showTitle();
    }

    void GlfwWindow::setTitleSuffix(std::string suffix)
    {
        if (suffix != titleSuffix_) {
            titleSuffix_ = std::move(suffix);
            showTitle();
        }
    }

    void GlfwWindow::showTitle()
    {
        shownTitle_ = baseTitle_ + titleSuffix_;
        glfwSetWindowTitle(window_.get(), shownTitle_.c_str());
    }

    void GlfwWindow::resize(SizeI size)
    {
        // In another mode the size is kept for when the window is windowed again (WindowModes).
        if (!modes_.rememberSize(size)) glfwSetWindowSize(window_.get(), size.width, size.height);
    }

    void GlfwWindow::setMode(WindowMode mode)
    {
        if (mode == modes_.mode()) return;
#if defined(__APPLE__)
        if (!nativeFullscreen_) {
            nativeFullscreen_ = std::make_unique<MacFullscreen>(window_.get(), [this](bool entered) { modes_.nativeFullscreenChanged(entered); });
        }
#endif
        modes_.setMode(mode);
    }

    // --- WindowSystem -----------------------------------------------------------------------------------------

    bool GlfwWindow::hasScreen() const
    {
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        return monitor != nullptr && glfwGetVideoMode(monitor) != nullptr;
    }

    WindowGeometry GlfwWindow::geometry() const
    {
        WindowGeometry where;
        glfwGetWindowPos(window_.get(), &where.x, &where.y);
        glfwGetWindowSize(window_.get(), &where.width, &where.height);
        return where;
    }

    void GlfwWindow::makeWindowed(const WindowGeometry& where)
    {
        glfwSetWindowAttrib(window_.get(), GLFW_DECORATED, GLFW_TRUE);
        glfwSetWindowMonitor(window_.get(), nullptr, where.x, where.y, where.width, where.height, GLFW_DONT_CARE);
    }

    void GlfwWindow::makeBorderless()
    {
        GLFWwindow* window = window_.get();
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* video = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (video == nullptr) {
            return;
        }
        int monitorX = 0;
        int monitorY = 0;
        glfwGetMonitorPos(monitor, &monitorX, &monitorY);
        // Leave exclusive fullscreen first, then make an undecorated window as big as the screen.
        glfwSetWindowMonitor(window, nullptr, monitorX, monitorY, video->width, video->height, GLFW_DONT_CARE);
        glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_FALSE);
        glfwSetWindowPos(window, monitorX, monitorY);
        glfwSetWindowSize(window, video->width, video->height);
    }

    void GlfwWindow::makeExclusiveFullscreen()
    {
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* video = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (video == nullptr) return;
        glfwSetWindowMonitor(window_.get(), monitor, 0, 0, video->width, video->height, video->refreshRate);
    }

    void GlfwWindow::restoreDecorated(const WindowGeometry& where)
    {
        glfwSetWindowAttrib(window_.get(), GLFW_DECORATED, GLFW_TRUE);
        glfwSetWindowPos(window_.get(), where.x, where.y);
        glfwSetWindowSize(window_.get(), where.width, where.height);
    }

    bool GlfwWindow::requestNativeFullscreen(bool on)
    {
#if defined(__APPLE__)
        return nativeFullscreen_ && nativeFullscreen_->request(on);
#else
        static_cast<void>(on);
        return false; // only macOS has a native full screen
#endif
    }

    void GlfwWindow::setCursorCaptured(bool captured)
    {
        glfwSetInputMode(window_.get(), GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }

} // Lens::Internal
