#include "LoadingScreen.hpp"

#include <cstdio>
#include "LoadingLayout.hpp"

namespace Bench {

    void drawLoadingScreen(Lens::Canvas& canvas, const LoadingInfo& info)
    {
        const Lens::Size screen = canvas.size();
        const LoadingLayout layout = loadingLayout(screen.width, screen.height, info.fraction);
        canvas.rect(Lens::Rect(0.0f, 0.0f, screen.width, screen.height), Lens::Color::fromHex(0x05070d));

        const auto centred = [&](float y, const std::string& text, float size, const Lens::Color& color) {
            canvas.text({layout.centreX, y}, text, {.size = size, .color = color, .align = Lens::TextAlign::Center});
        };
        centred(layout.titleY, info.title, layout.titleSize, Lens::Color::fromHex(0xe8ecf4));
        if (!info.scene.empty()) centred(layout.sceneY, info.scene, layout.sceneSize, Lens::Color::fromHex(0xf0b060));

        const auto rect = [](const LayoutRect& r) { return Lens::Rect(r.x, r.y, r.width, r.height); };
        canvas.rect(rect(layout.bar), Lens::Color::fromHex(0x3a4254));
        canvas.rect(Lens::Rect(layout.bar.x + 1.0f, layout.bar.y + 1.0f, layout.bar.width - 2.0f, layout.bar.height - 2.0f), Lens::Color::fromHex(0x0b0f18));
        if (layout.fill.width > 0.0f) canvas.rect(rect(layout.fill), Lens::Color::fromHex(0xf0a040));

        if (!info.label.empty()) centred(layout.labelY, info.label, layout.labelSize, Lens::Color::fromHex(0x9aa4b8));
        char percent[16];
        std::snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(info.fraction * 100.0f + 0.5f));
        centred(layout.percentY, percent, layout.percentSize, Lens::Color::fromHex(0xe8ecf4));
        if (!info.footer.empty()) centred(canvas.size().height - layout.percentSize * 2.5f, info.footer, layout.percentSize * 0.8f, Lens::Color::fromHex(0x586075));
    }

} // Bench
