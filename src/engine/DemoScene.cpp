#include <lens/engine/DemoScene.hpp>

#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace Lens::Engine {

    DemoScene buildDemoScene(Assets& assets, Scene& scene)
    {
        const MeshHandle cube = assets.addMesh(makeCube());
        const MaterialHandle checker = assets.addMaterial(makeCheckerboard());

        DemoScene demo;
        demo.spinning = scene.createEntity("Spinning cube");
        scene.add<MeshRenderer>(demo.spinning, MeshRenderer{cube, checker});

        demo.circling = scene.createEntity("Circling cube", Transform{{}, {1.0f, 0.0f, 0.0f, 0.0f}, glm::vec3(0.4f)});
        scene.add<MeshRenderer>(demo.circling, MeshRenderer{cube, checker});

        demo.floor = scene.createEntity("Floor", Transform{{0.0f, -1.3f, 0.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, {7.0f, 0.1f, 7.0f}});
        scene.add<MeshRenderer>(demo.floor, MeshRenderer{cube, checker});

        // A camera in front of the scene looking at its centre. quatLookAt builds the rotation that faces a direction.
        Transform cameraTransform;
        cameraTransform.position = {0.0f, 1.5f, 4.0f};
        cameraTransform.rotation = glm::quatLookAt(glm::normalize(-cameraTransform.position), glm::vec3(0.0f, 1.0f, 0.0f));
        demo.camera = scene.createEntity("Camera", cameraTransform);
        scene.add<CameraComponent>(demo.camera);
        scene.setActiveCamera(demo.camera);

        demo.light = scene.createEntity("Sun");
        scene.add<DirectionalLight>(demo.light);

        animateDemoScene(scene, demo, 0.0);
        return demo;
    }

    std::vector<Entity> placeModelOnDemoFloor(Scene& scene, const Model& model)
    {
        // The floor's top surface is at y = -1.25.
        return scene.instantiate(model, Transform{{0.0f, -1.25f, -1.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, glm::vec3(1.0f)});
    }

    void animateDemoScene(Scene& scene, const DemoScene& demo, double time)
    {
        const auto t = static_cast<float>(time);

        scene.get<Transform>(demo.spinning).rotation = glm::angleAxis(t * 0.9f, glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f)));

        Transform& circling = scene.get<Transform>(demo.circling);
        circling.position = {2.2f * std::cos(t), 0.4f * std::sin(2.0f * t), 2.2f * std::sin(t)};
        circling.rotation = glm::angleAxis(-2.0f * t, glm::vec3(0.0f, 1.0f, 0.0f));
    }

} // Lens::Engine
