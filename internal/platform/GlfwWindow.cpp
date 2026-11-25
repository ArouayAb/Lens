#include "platform/GlfwWindow.hpp"

#include <optional>
#include <stdexcept>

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

    GlfwWindow::GlfwWindow(const WindowSettings& settings, InputSink& input)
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
        return {width, height};
    }

    SizeI GlfwWindow::framebufferSize() const
    {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_.get(), &width, &height);
        return {width, height};
    }

    void GlfwWindow::setTitle(const char* title)
    {
        glfwSetWindowTitle(window_.get(), title);
    }

    void GlfwWindow::resize(SizeI size)
    {
        glfwSetWindowSize(window_.get(), size.width, size.height);
    }

    void GlfwWindow::setCursorCaptured(bool captured)
    {
        glfwSetInputMode(window_.get(), GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }

} // Lens::Internal
