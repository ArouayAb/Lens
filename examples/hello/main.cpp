// The smallest Lens program: a spinning cube. It needs only <lens/lens.hpp> and the Lens library.
#include <lens/lens.hpp>

#include <iostream>

// Your own game logic: a script is attached to an entity and runs every frame.
class Spinner final : public Lens::Script {
public:
    void onUpdate(Lens::ScriptContext& context) override
    {
        context.transform().rotation = Lens::Quat::angleAxis(Lens::Angle::radians(static_cast<float>(context.time)), {0.0f, 1.0f, 0.0f});
    }
};

int main()
{
    try {
        auto engine = Lens::Engine::create({.title = "Lens - hello"});
        Lens::Scene& scene = engine->scene();

        scene.create("Camera").setCamera();
        scene.transform(scene.find("Camera")).position = {0.0f, 1.0f, 4.0f};
        scene.setActiveCamera(scene.find("Camera"));
        scene.create("Sun").setLight();
        scene.create("Cube").setMesh(engine->assets().cube(), engine->assets().checkerMaterial()).addScript<Spinner>();

        engine->run();
    } catch (const Lens::Error& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
