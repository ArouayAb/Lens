#pragma once

#include <lens/Handles.hpp>
#include <lens/core/Color.hpp>
#include <lens/core/Math.hpp>
#include <lens/core/Rect.hpp>
#include <string>

namespace Lens {

    enum class TextAlign {
        Left,   // the position is where the text starts
        Center, // the position is the middle of each line
        Right,  // the position is where each line ends
    };

    // How a piece of text looks. Every field has a default, so you only say what is different: `{.size = 32, .color = Color::red()}`.
    struct TextStyle {
        FontHandle font{};                      // a font from Assets::loadFont; the invalid handle is the font of the engine (a monospace one)
        float size{16.0f};                      // the height of the letters in screen units, as a line of text: from the top of a tall letter to the bottom of a hanging one
        Color color{Color::white()};            // as you see it (sRGB); the alpha makes it see-through
        TextAlign align{TextAlign::Left};
    };

    // A flat picture on top of the game, for scores, health bars, messages and menus: text and rectangles at places on the screen. It is immediate: what
    // you draw is shown by the frame you draw it in (the one that ends with Engine::endFrame) and by pictures made after it, and is gone when the next
    // frame begins, so draw it every frame, from an Entity's onUpdate or a Game's hook:
    //
    //     Lens::Canvas& ui = engine->canvas();
    //     ui.rect({20, 20, 204, 16}, Color::fromHex(0x101010, 0.6f));                          // a bar's frame
    //     ui.rect({22, 22, 200 * health, 12}, Color::fromHex(0x40C060));                        // and its fill
    //     ui.text({20, 44}, "Coins 3/8", {.size = 24});
    //     ui.text({ui.size().width / 2, 100}, "YOU WIN", {.size = 64, .align = TextAlign::Center});
    //
    // **Units.** Everything is in screen units: the size of the window (Window::size), with the origin at its top left and y pointing down. A screen with a
    // finer pixel grid (a Retina screen) shows the same layout with sharper letters, not smaller ones. In an engine without a window the screen is as big as
    // the window the settings ask for (settings().graphics.windowSize) and a unit is a pixel. A picture made with Engine::renderToImage shows the canvas
    // scaled to fit.
    //
    // **Order.** The canvas is drawn after the scene and its tone mapping, so colours are not changed by them, and under the developer overlay. Things
    // drawn first are under things drawn later. Letters are drawn from the characters between space and ~ (plain ASCII); a new line (\n) starts a line
    // under the last; other characters leave a gap.
    class Canvas {
    public:
        // The size of what the canvas is drawn on, in screen units. It follows the window when it is resized.
        [[nodiscard]] virtual Size size() const = 0;

        // A rectangle with this colour: x, y, width and height.
        virtual void rect(const Rect& area, const Color& color) = 0;

        // Text with `position` as the top left of its first line (see TextAlign for the other anchors).
        virtual void text(const Vec2& position, const char* text, const TextStyle& style) = 0;
        void text(const Vec2& position, const char* text) { this->text(position, text, TextStyle{}); }
        void text(const Vec2& position, const std::string& text, const TextStyle& style = {}) { this->text(position, text.c_str(), style); }

        // How much room the text takes, in screen units: the widest line, and all the lines. Lets you centre it or put a frame around it.
        [[nodiscard]] virtual Size measure(const char* text, const TextStyle& style) const = 0;
        [[nodiscard]] Size measure(const char* text) const { return measure(text, TextStyle{}); }
        [[nodiscard]] Size measure(const std::string& text, const TextStyle& style = {}) const { return measure(text.c_str(), style); }

    protected:
        ~Canvas() = default; // owned by the Engine
    };

} // Lens
