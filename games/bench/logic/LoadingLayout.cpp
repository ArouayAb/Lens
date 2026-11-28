#include "LoadingLayout.hpp"

#include <algorithm>

namespace Bench {

    LoadingLayout loadingLayout(float screenWidth, float screenHeight, float fraction)
    {
        fraction = std::clamp(fraction, 0.0f, 1.0f);
        const float unit = std::min(screenWidth, screenHeight * 16.0f / 9.0f) / 1280.0f; // everything is drawn for a 1280 wide screen and grows with it
        LoadingLayout layout{};
        layout.centreX = screenWidth * 0.5f;
        const float barWidth = std::min(screenWidth * 0.6f, 760.0f * unit);
        const float barHeight = 14.0f * unit;
        const float barX = (screenWidth - barWidth) * 0.5f;
        const float barY = screenHeight * 0.58f;
        layout.bar = {barX, barY, barWidth, barHeight};
        const float inset = 2.0f * unit;
        layout.fill = {barX + inset, barY + inset, (barWidth - 2.0f * inset) * fraction, barHeight - 2.0f * inset};
        layout.titleSize = 54.0f * unit;
        layout.titleY = screenHeight * 0.32f;
        layout.sceneSize = 24.0f * unit;
        layout.sceneY = layout.titleY + layout.titleSize + 18.0f * unit;
        layout.labelSize = 18.0f * unit;
        layout.labelY = barY + barHeight + 16.0f * unit;
        layout.percentSize = 18.0f * unit;
        layout.percentY = layout.labelY + layout.labelSize + 10.0f * unit;
        return layout;
    }

} // Bench
