# Text and rectangles on the screen: the canvas

`engine->canvas()` draws flat things on top of the game, for scores, bars, messages and menus: **text** and **filled rectangles**. It is the part of Lens a
player reads; the developer overlay (F3) and the debug shapes are for the developer.

```cpp
Lens::Canvas& ui = engine->canvas();
ui.rect({20, 20, 204, 16}, Color::fromHex(0x101010, 0.6f));                       // a bar's frame (x, y, width, height)
ui.rect({22, 22, 200 * health, 12}, Color::fromHex(0x40C060));                     // and its fill
ui.text({20, 44}, "Coins 3/8", {.size = 24});
ui.text({ui.size().width / 2, 100}, "YOU WIN", {.size = 64, .align = Lens::TextAlign::Center});
Lens::Size room = ui.measure("YOU WIN", {.size = 64});                              // how much room it takes, to put a frame around it
```

* **Immediate.** What you draw is shown by the frame you draw it in and by pictures made after that frame, and is gone when the next frame begins. So you draw
  it again every frame, from an `Entity`'s `onUpdate` or a `Game`'s hook (Collector does it in `Round::drawHud`). Nothing is kept between frames, so there is
  nothing to remove or update.
* **Units.** Positions and sizes are in **screen units**: the size of the window (`Window::size()`), origin at the top left, y down. A screen with a finer pixel grid
  (a Retina screen, where one unit is two pixels) shows the same layout with sharper letters, not smaller ones. `size()` is the screen's size in units and follows the
  window when it is resized. An engine without a window has the size the settings ask for (`graphics.windowSize`, at least 160) and a unit is a pixel. A picture made
  with `renderToImage` shows the canvas scaled to fit it (the same size when the picture is the size of the screen).
* **Text.** `TextStyle` has `font`, `size`, `color` and `align`, all optional. `size` is the height of a line in units. The position is the top left of the first
  line; with `TextAlign::Center` or `Right` it is the middle or the end of each line. A new line (`\n`) starts a line under the last. Colours are sRGB, as you see
  them, with an alpha. Letters from space to `~` (plain ASCII) are drawn; any other character leaves a gap.
* **Fonts.** Without a font, text uses the engine's own, Roboto Mono (monospace). `assets.loadFont("fonts/Mine.ttf")` gives a `FontHandle` for any TrueType file; pass it
  as `TextStyle::font`. Fonts are assets like the others: shared by file, released with `release`, found by name. Text written with a font before it was released is
  still drawn, and a released or unknown font is the engine's. Fonts are trusted like code: `stb_truetype`, which reads them, does not defend against damaged ones.
  Cut-off and obviously broken files are refused with an error; a font that is damaged in the middle of its glyph data may not be.
* **Order.** The canvas is drawn after the scene and its tone mapping (so colours are not changed by exposure or a curve) and under the developer overlay. Things
  drawn first are under things drawn later, rectangles and text alike.
* **Limits.** 4096 things a frame (more are dropped), 4 to 256 pixels for the height of a letter (other sizes are brought into that range).

## How it works

The overlay's 2D pass draws it: every letter and rectangle is a small textured quad, with alpha blending, one draw for all of them. Each font and size in use is baked
into a picture of its letters on the CPU (`FontBank`, `OverlayFont`: stb_truetype, at the real pixel size, so letters are crisp), and the pictures are stacked in one
atlas texture (`OverlayRenderer`). When a frame uses a size for the first time the atlas is made again, which waits for the GPU once; sizes in use stay in the atlas, so
the same text costs nothing extra the next frame. `measure` uses the same bakes as drawing, so a text is exactly as big as it was measured.
