// The smallest Lens program: a spinning cube. There is no main() and no engine setup: this file is one Entity class, and the engine finds it.
//
//   lens.json    the project: its title and the scene to start with
//   hello.json   the scene: a camera, a light, and a cube whose "type" is Spinner
//   this file    what a Spinner does
//
// Everything else (the window, the graphics, the frame loop, the command line: try --help) is the engine's job.
#include <lens/lens.hpp>

class Spinner final : public Lens::Entity {
public:
    // The engine calls this on every Spinner, every frame.
    void onUpdate() override { transform().rotation = Lens::Quat::angleAxis(Lens::Angle::radians(static_cast<float>(time())), Lens::Vec3::unitY()); }
};

LENS_ENTITY(Spinner); // that is all it takes for hello.json to say { "type": "Spinner" }
