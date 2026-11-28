#pragma once

#include <lens/lens.hpp>
#include <string>

namespace Bench {

    // What the loading screen says.
    struct LoadingInfo {
        std::string title{"LENS BENCHMARK"};
        std::string scene;       // the name of the scene that is being made
        std::string label;       // what is being made now
        float fraction{0.0f};    // how much is done, 0 to 1
        std::string footer;      // under the bar: the machine and the choices of the run
    };

    // Draws the loading screen on the canvas: a dark screen with the title, the name of the scene, a progress bar and what is being made. Call it every frame while the scene is made (the canvas is immediate).
    void drawLoadingScreen(Lens::Canvas& canvas, const LoadingInfo& info);

} // Bench
