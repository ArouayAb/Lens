#include <lens/platform/Window.hpp>

#include <optional>
#include <stdexcept>

namespace Lens::Platform {

    namespace {

        std::optional<Key> toKey(int glfwKey)
        {
            switch (glfwKey) {
                case GLFW_KEY_W: return Key::W;
                case GLFW_KEY_A: return Key::A;
                case GLFW_KEY_S: return Key::S;
                case GLFW_KEY_D: return Key::D;
                case GLFW_KEY_Q: return Key::Q;
                case GLFW_KEY_E: return Key::E;
                case GLFW_KEY_SPACE: return Key::Space;
                case GLFW_KEY_LEFT_SHIFT: return Key::LeftShift;
                case GLFW_KEY_LEFT_CONTROL: return Key::LeftControl;
                case GLFW_KEY_ESCAPE: return Key::Escape;
                case GLFW_KEY_LEFT: return Key::Left;
                case GLFW_KEY_RIGHT: return Key::Right;
                case GLFW_KEY_UP: return Key::Up;
                case GLFW_KEY_DOWN: return Key::Down;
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

        Input& inputOf(GLFWwindow* window)
        {
            return *static_cast<Input*>(glfwGetWindowUserPointer(window));
        }

    } // namespace

    Window::Window()
    {
        if (glfwInit() != GLFW_TRUE) {
            throw std::runtime_error("Failed to initialize GLFW");
        }

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // Vulkan: do not create an OpenGL context
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

        window_.reset(glfwCreateWindow(static_cast<int>(width_), static_cast<int>(height_), "Lens", nullptr, nullptr));
        if (!window_) {
            glfwTerminate();
            throw std::runtime_error("Failed to create the window");
        }

        // GLFW calls back into C functions; the user pointer lets them find this window's Input.
        glfwSetWindowUserPointer(window_.get(), &input_);
        glfwSetKeyCallback(window_.get(), [](GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
            if (const auto mapped = toKey(key)) {
                inputOf(window).keyEvent(*mapped, action != GLFW_RELEASE);
            }
        });
        glfwSetMouseButtonCallback(window_.get(), [](GLFWwindow* window, int button, int action, int /*mods*/) {
            if (const auto mapped = toMouseButton(button)) {
                inputOf(window).mouseButtonEvent(*mapped, action != GLFW_RELEASE);
            }
        });
        glfwSetCursorPosCallback(window_.get(), [](GLFWwindow* window, double x, double y) {
            inputOf(window).cursorEvent(x, y);
        });
        glfwSetScrollCallback(window_.get(), [](GLFWwindow* window, double /*x*/, double y) {
            inputOf(window).scrollEvent(y);
        });
    }

    Window::~Window()
    {
        window_.reset(); // destroy the window while GLFW is still initialized
        glfwTerminate();
    }

    void Window::pollEvents()
    {
        glfwPollEvents();
    }

    bool Window::shouldClose() const
    {
        return glfwWindowShouldClose(window_.get()) == GLFW_TRUE;
    }

    void Window::setTitle(const std::string& title)
    {
        glfwSetWindowTitle(window_.get(), title.c_str());
    }

    void Window::setCursorCaptured(bool captured)
    {
        glfwSetInputMode(window_.get(), GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }

    std::pair<int, int> Window::framebufferSize() const
    {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_.get(), &width, &height);
        return {width, height};
    }

} // Lens::Platform
