#pragma once

namespace Bench {

    struct LayoutRect {
        float x, y, width, height;
    };

    // Where everything of the loading screen goes, for a screen of this size in screen units: the progress bar's frame and fill, and the lines of text above and below it.
    struct LoadingLayout {
        LayoutRect bar;        // the frame
        LayoutRect fill;       // the part that is done, inside the frame
        float titleY;          // the top of the title, centred on x
        float titleSize;
        float sceneY;          // the name of the scene
        float sceneSize;
        float labelY;          // what is being made, under the bar
        float labelSize;
        float percentY;        // the number, under the label
        float percentSize;
        float centreX;
    };

    // `fraction` is how much is done, from 0 to 1 (anything else is brought into that).
    [[nodiscard]] LoadingLayout loadingLayout(float screenWidth, float screenHeight, float fraction);

} // Bench
