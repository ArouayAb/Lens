#pragma once

#include <lens/engine/Renderer.hpp>

namespace Lens::Engine {

    // The entry point of a Lens program: owns the renderer and runs it until the window closes.
    class Application {
    public:
        void run();

    private:
        Renderer renderer_;
    };

} // Lens::Engine
