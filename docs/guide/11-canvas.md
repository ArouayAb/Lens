# 11. Text and HUD: the canvas

`engine->canvas()` draws flat things on top of the game: **text** and **filled rectangles**. It is for what a *player* reads: scores, health bars, messages, menus.
(The developer overlay and debug shapes, [chapter 13](13-debugging-and-testing.md), are for the developer.)

```cpp
Lens::Canvas& ui = engine->canvas();
ui.rect({20, 20, 204, 16}, Lens::Color::fromHex(0x101010, 0.6f));                  // a bar's frame (x, y, width, height)
ui.rect({22, 22, 200 * health, 12}, Lens::Color::fromHex(0x40C060));                // and its fill
ui.text({20, 44}, "Coins 3/8", {.size = 24});
ui.text({ui.size().width / 2, 100}, "YOU WIN", {.size = 64, .align = Lens::TextAlign::Center});
Lens::Size room = ui.measure("YOU WIN", {.size = 64});                              // how much room it takes, to put a frame around it
```

## It is immediate

What you draw is shown by the frame you draw it in and by pictures made after that frame, and it is **gone when the next frame begins**. So you **draw it again every frame**, from an
entity's `onUpdate` (if it has the canvas) or from `Game::onUpdate`. Nothing is kept between frames, so there is nothing to remove or update:

```cpp
void onUpdate(double) override
{
    Lens::Canvas& ui = engine_->canvas();
    ui.text({20, 20}, "Score " + std::to_string(score_), {.size = 28});
    if (gameOver_) ui.text({ui.size().width / 2, ui.size().height / 2}, "GAME OVER", {.size = 72, .align = Lens::TextAlign::Center});
}
```

The canvas belongs to the engine, so entities do not reach it directly: draw from your `Game` (the usual place), or give an entity the `Canvas&`.

## Units

Positions and sizes are in **screen units**: the size of the window (`Window::size()`), origin at the **top left**, **y down**. A screen with a finer pixel grid (Retina: one unit is two pixels) shows
the same layout with sharper letters, not smaller ones. `ui.size()` is the screen's size in units and follows the window when it is resized, so lay out from `size()`, not from a number.

An engine without a window has the size the settings ask for (`graphics.windowSize`, at least 160) and one unit is one pixel. A picture made with `renderToImage` shows the canvas scaled to fit.

## Text

`TextStyle` has `font`, `size`, `color` and `align`, all optional (so you write `{.size = 32, .color = Lens::Color::red()}`):

| Field | Meaning |
|---|---|
| `font` | a `FontHandle` from `assets.loadFont(...)`; the invalid handle (default) is the engine's own monospace font (Roboto Mono) |
| `size` | the height of a line in units: from the top of a tall letter to the bottom of a hanging one. Default 16. Clamped to 4..256. |
| `color` | **sRGB**, as you see it, with an alpha for see-through |
| `align` | `Left` (position is where the text starts), `Center` (the middle of each line) or `Right` (where each line ends) |

* The position is the **top left of the first line**. `\n` starts a line under the last.
* Characters from space to `~` (plain **ASCII**) are drawn; any other character leaves a gap.
* `measure(text, style)` returns the widest line and the height of all lines, with exactly the same measurements drawing uses: use it to centre things or draw a box around text.
* `text()` and `measure()` also take a `std::string`.

```cpp
// A message with a background box
const char* message = "Press R to restart";
const Lens::TextStyle style{.size = 28, .align = Lens::TextAlign::Center};
const Lens::Size room = ui.measure(message, style);
const Lens::Vec2 middle{ui.size().width / 2, ui.size().height - 60};
ui.rect({middle.x - room.width / 2 - 12, middle.y - 8, room.width + 24, room.height + 16}, Lens::Color::black().withAlpha(0.6f));
ui.text({middle.x, middle.y}, message, style);
```

## Fonts

```cpp
Lens::FontHandle font = assets.loadFont("fonts/Mine.ttf");
ui.text({20, 20}, "Hello", {.font = font, .size = 32});
assets.release(font);
```

Fonts are assets like the others: shared by file, released with `release`, found by name (`findFont`). Text written with a font before it was released is still drawn that frame, and a released or unknown
font falls back to the engine's. Fonts are **trusted like code**: the TrueType reader does not defend against damaged files. Cut-off and obviously broken files are refused with an error.

## Order and limits

* The canvas is drawn **after** the scene and its tone mapping, so colours are not changed by exposure or the tone mapper, and **under** the developer overlay.
* Things drawn first are under things drawn later (rectangles and text alike).
* At most **4096 things a frame** (more are dropped). Text height is limited to 4 to 256.
* Rectangles are axis-aligned and filled; there are no images, borders, rounded corners or clipping yet. Build a frame from four rectangles, a menu from text and rectangles, and
  hit-test a button with `Rect::contains(mouse / contentScale)`.

## A button, with the mouse

```cpp
const Lens::Rect button{ui.size().width / 2 - 100, 300, 200, 48};
const Lens::Vec2 mouse = engine->input().mousePosition() / engine->window()->contentScale();
const bool hot = button.contains(mouse);
ui.rect(button, hot ? Lens::Color::fromHex(0x4070D0) : Lens::Color::fromHex(0x305090));
ui.text(button.center(), "Play", {.size = 28, .align = Lens::TextAlign::Center});    // note: the text's top-left is the anchor; nudge by half its height if you want it centred
if (hot && engine->input().wasPressed(Lens::MouseButton::Left)) startGame();
```

(The canvas has no layout system: it is a drawing surface. Menus are a few lines of your own code.)
