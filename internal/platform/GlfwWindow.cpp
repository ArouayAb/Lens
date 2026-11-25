#include "platform/GlfwWindow.hpp"
#include "util/Log.hpp"

#include <optional>
#include <stdexcept>

namespace Lens::Internal {

    namespace {

        std::optional<Key> toKey(int glfwKey)
        {
            LENS_LOG_BEGIN(debug, "toKey", glfwKey);
            if (glfwKey >= GLFW_KEY_A && glfwKey <= GLFW_KEY_Z) {
                LENS_RETURN(debug, "toKey", static_cast<Key>(static_cast<int>(Key::A) + (glfwKey - GLFW_KEY_A)));
            }
            if (glfwKey >= GLFW_KEY_0 && glfwKey <= GLFW_KEY_9) {
                LENS_RETURN(debug, "toKey", static_cast<Key>(static_cast<int>(Key::Num0) + (glfwKey - GLFW_KEY_0)));
            }
            if (glfwKey >= GLFW_KEY_F1 && glfwKey <= GLFW_KEY_F12) {
                LENS_RETURN(debug, "toKey", static_cast<Key>(static_cast<int>(Key::F1) + (glfwKey - GLFW_KEY_F1)));
            }
            switch (glfwKey) {
                case GLFW_KEY_SPACE: LENS_RETURN(debug, "toKey", Key::Space);
                case GLFW_KEY_ENTER: LENS_RETURN(debug, "toKey", Key::Enter);
                case GLFW_KEY_ESCAPE: LENS_RETURN(debug, "toKey", Key::Escape);
                case GLFW_KEY_TAB: LENS_RETURN(debug, "toKey", Key::Tab);
                case GLFW_KEY_BACKSPACE: LENS_RETURN(debug, "toKey", Key::Backspace);
                case GLFW_KEY_DELETE: LENS_RETURN(debug, "toKey", Key::Delete);
                case GLFW_KEY_INSERT: LENS_RETURN(debug, "toKey", Key::Insert);
                case GLFW_KEY_HOME: LENS_RETURN(debug, "toKey", Key::Home);
                case GLFW_KEY_END: LENS_RETURN(debug, "toKey", Key::End);
                case GLFW_KEY_PAGE_UP: LENS_RETURN(debug, "toKey", Key::PageUp);
                case GLFW_KEY_PAGE_DOWN: LENS_RETURN(debug, "toKey", Key::PageDown);
                case GLFW_KEY_LEFT: LENS_RETURN(debug, "toKey", Key::Left);
                case GLFW_KEY_RIGHT: LENS_RETURN(debug, "toKey", Key::Right);
                case GLFW_KEY_UP: LENS_RETURN(debug, "toKey", Key::Up);
                case GLFW_KEY_DOWN: LENS_RETURN(debug, "toKey", Key::Down);
                case GLFW_KEY_LEFT_SHIFT: LENS_RETURN(debug, "toKey", Key::LeftShift);
                case GLFW_KEY_RIGHT_SHIFT: LENS_RETURN(debug, "toKey", Key::RightShift);
                case GLFW_KEY_LEFT_CONTROL: LENS_RETURN(debug, "toKey", Key::LeftControl);
                case GLFW_KEY_RIGHT_CONTROL: LENS_RETURN(debug, "toKey", Key::RightControl);
                case GLFW_KEY_LEFT_ALT: LENS_RETURN(debug, "toKey", Key::LeftAlt);
                case GLFW_KEY_RIGHT_ALT: LENS_RETURN(debug, "toKey", Key::RightAlt);
                default: LENS_RETURN(debug, "toKey", std::nullopt);
            }
        }

        std::optional<MouseButton> toMouseButton(int glfwButton)
        {
            LENS_LOG_BEGIN(debug, "toMouseButton", glfwButton);
            switch (glfwButton) {
                case GLFW_MOUSE_BUTTON_LEFT: LENS_RETURN(debug, "toMouseButton", MouseButton::Left);
                case GLFW_MOUSE_BUTTON_RIGHT: LENS_RETURN(debug, "toMouseButton", MouseButton::Right);
                case GLFW_MOUSE_BUTTON_MIDDLE: LENS_RETURN(debug, "toMouseButton", MouseButton::Middle);
                default: LENS_RETURN(debug, "toMouseButton", std::nullopt);
            }
        }

        InputSink& sinkOf(GLFWwindow* window)
        {
            LENS_LOG_BEGIN(debug, "sinkOf", window);
            LENS_RETURN(debug, "sinkOf", *static_cast<InputSink*>(glfwGetWindowUserPointer(window)));
        }

    } // namespace

    GlfwWindow::GlfwWindow(const WindowSettings& settings, InputSink& input)
    {
        LENS_LOG_BEGIN(info, "GlfwWindow::GlfwWindow", settings, input);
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
        LENS_LOG_END(info, "GlfwWindow::GlfwWindow");
    }

    GlfwWindow::~GlfwWindow()
    {
        LENS_LOG_BEGIN(info, "GlfwWindow::~GlfwWindow");
        window_.reset(); // destroy the window while GLFW is still initialized
        glfwTerminate();
        LENS_LOG_END(info, "GlfwWindow::~GlfwWindow");
    }

    void GlfwWindow::pollEvents()
    {
        LENS_LOG_BEGIN(trace, "GlfwWindow::pollEvents");
        glfwPollEvents();
        LENS_LOG_END(trace, "GlfwWindow::pollEvents");
    }

    SizeI GlfwWindow::size() const
    {
        LENS_LOG_BEGIN(trace, "GlfwWindow::size");
        int width = 0;
        int height = 0;
        glfwGetWindowSize(window_.get(), &width, &height);
        LENS_RETURN(trace, "GlfwWindow::size", SizeI{width, height});
    }

    SizeI GlfwWindow::framebufferSize() const
    {
        LENS_LOG_BEGIN(trace, "GlfwWindow::framebufferSize");
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_.get(), &width, &height);
        LENS_RETURN(trace, "GlfwWindow::framebufferSize", SizeI{width, height});
    }

    float GlfwWindow::contentScale() const
    {
        LENS_LOG_BEGIN(trace, "GlfwWindow::contentScale");
        const SizeI window = size();
        const SizeI framebuffer = framebufferSize();
        // The ratio of the two sizes (not the monitor's setting): it is what the drawable area really is.
        LENS_RETURN(trace, "GlfwWindow::contentScale", window.width > 0 && framebuffer.width > 0 ? static_cast<float>(framebuffer.width) / static_cast<float>(window.width) : 1.0f);
    }

    void GlfwWindow::setTitle(const char* title)
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::setTitle", title);
        baseTitle_ = title != nullptr ? title : "";
        showTitle();
        LENS_LOG_END(debug, "GlfwWindow::setTitle");
    }

    void GlfwWindow::setTitleSuffix(std::string suffix)
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::setTitleSuffix", suffix);
        if (suffix != titleSuffix_) {
            titleSuffix_ = std::move(suffix);
            showTitle();
        }
        LENS_LOG_END(debug, "GlfwWindow::setTitleSuffix");
    }

    void GlfwWindow::showTitle()
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::showTitle");
        shownTitle_ = baseTitle_ + titleSuffix_;
        glfwSetWindowTitle(window_.get(), shownTitle_.c_str());
        LENS_LOG_END(debug, "GlfwWindow::showTitle");
    }

    void GlfwWindow::resize(SizeI size)
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::resize", size);
        if (mode_ != WindowMode::Windowed) {
            // Not now: the size is the one the window gets when it goes back to windowed.
            windowedWidth_ = size.width;
            windowedHeight_ = size.height;
            LENS_RETURN_VOID(debug, "GlfwWindow::resize");
        }
        glfwSetWindowSize(window_.get(), size.width, size.height);
        LENS_LOG_END(debug, "GlfwWindow::resize");
    }

    void GlfwWindow::applyBorderless()
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::applyBorderless");
        GLFWwindow* window = window_.get();
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* video = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (video == nullptr) {
            LENS_RETURN_VOID(debug, "GlfwWindow::applyBorderless");
        }
        int monitorX = 0;
        int monitorY = 0;
        glfwGetMonitorPos(monitor, &monitorX, &monitorY);
        // Leave exclusive fullscreen first, then make an undecorated window as big as the screen.
        glfwSetWindowMonitor(window, nullptr, monitorX, monitorY, video->width, video->height, GLFW_DONT_CARE);
        glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_FALSE);
        glfwSetWindowPos(window, monitorX, monitorY);
        glfwSetWindowSize(window, video->width, video->height);
        LENS_LOG_END(debug, "GlfwWindow::applyBorderless");
    }

#if defined(__APPLE__)
    void GlfwWindow::nativeFullscreenChanged(bool entered)
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::nativeFullscreenChanged", entered);
        const bool ours = transitioning_;
        transitioning_ = false;
        if (!ours) { // the player did it: the green button, or the system's keys
            mode_ = entered ? WindowMode::Fullscreen : WindowMode::Windowed;
            LENS_RETURN_VOID(debug, "GlfwWindow::nativeFullscreenChanged");
        }
        // A change we started has finished. A different mode may have been asked for meanwhile (a key pressed during the animation): go on.
        if (entered) {
            if (mode_ != WindowMode::Fullscreen) transitioning_ = nativeFullscreen_->request(false);
            LENS_RETURN_VOID(debug, "GlfwWindow::nativeFullscreenChanged");
        }
        if (mode_ == WindowMode::Fullscreen) {
            transitioning_ = nativeFullscreen_->request(true);
        } else if (mode_ == WindowMode::Borderless) {
            applyBorderless();
        }
        LENS_LOG_END(debug, "GlfwWindow::nativeFullscreenChanged");
    }
#endif

    void GlfwWindow::setMode(WindowMode mode)
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::setMode", mode);
        if (mode == mode_) {
            LENS_RETURN_VOID(debug, "GlfwWindow::setMode");
        }
#if defined(__APPLE__)
        if (!nativeFullscreen_) {
            nativeFullscreen_ = std::make_unique<MacFullscreen>(window_.get(), [this](bool entered) { nativeFullscreenChanged(entered); });
        }
        if (transitioning_) {
            mode_ = mode; // the system is still animating: this is settled when it is done
            LENS_RETURN_VOID(debug, "GlfwWindow::setMode");
        }
        if (mode_ == WindowMode::Fullscreen) {
            // Out of native full screen first; the window is only back (and can be made borderless) when the system says so.
            mode_ = mode;
            transitioning_ = nativeFullscreen_->request(false);
            if (!transitioning_ && mode == WindowMode::Borderless) applyBorderless();
            LENS_RETURN_VOID(debug, "GlfwWindow::setMode");
        }
        if (mode == WindowMode::Fullscreen) {
            if (mode_ == WindowMode::Windowed) { // remember the window before it leaves
                glfwGetWindowPos(window_.get(), &windowedX_, &windowedY_);
                glfwGetWindowSize(window_.get(), &windowedWidth_, &windowedHeight_);
            } else { // borderless: only a window with a title bar can go full screen, so make it one again, where it was
                glfwSetWindowAttrib(window_.get(), GLFW_DECORATED, GLFW_TRUE);
                glfwSetWindowPos(window_.get(), windowedX_, windowedY_);
                glfwSetWindowSize(window_.get(), windowedWidth_, windowedHeight_);
            }
            mode_ = WindowMode::Fullscreen;
            transitioning_ = nativeFullscreen_->request(true);
            LENS_RETURN_VOID(debug, "GlfwWindow::setMode");
        }
#endif
        GLFWwindow* window = window_.get();
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* video = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (mode != WindowMode::Windowed && video == nullptr) {
            LENS_RETURN_VOID(debug, "GlfwWindow::setMode"); // no screen to fill (a headless machine)
        }

        if (mode_ == WindowMode::Windowed) { // remember the window before it leaves
            glfwGetWindowPos(window, &windowedX_, &windowedY_);
            glfwGetWindowSize(window, &windowedWidth_, &windowedHeight_);
        }

        switch (mode) {
            case WindowMode::Windowed:
                glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_TRUE);
                glfwSetWindowMonitor(window, nullptr, windowedX_, windowedY_, windowedWidth_, windowedHeight_, GLFW_DONT_CARE);
                break;
            case WindowMode::Borderless:
                applyBorderless();
                break;
            case WindowMode::Fullscreen:
                glfwSetWindowMonitor(window, monitor, 0, 0, video->width, video->height, video->refreshRate);
                break;
        }
        mode_ = mode;
        LENS_LOG_END(debug, "GlfwWindow::setMode");
    }

    void GlfwWindow::setCursorCaptured(bool captured)
    {
        LENS_LOG_BEGIN(debug, "GlfwWindow::setCursorCaptured", captured);
        glfwSetInputMode(window_.get(), GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        LENS_LOG_END(debug, "GlfwWindow::setCursorCaptured");
    }

} // Lens::Internal
