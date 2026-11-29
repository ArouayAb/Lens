#include "engine/frame/SceneCamera.hpp"

#include "engine/scene/SceneImpl.hpp"

namespace Lens::Internal {

    Camera sceneCamera(const SceneImpl& scene)
    {
        Camera camera;
        const EntityId cameraEntity = scene.activeCamera();
        if (scene.hasCamera(cameraEntity)) {
            const Transform transform = scene.worldTransform(cameraEntity); // in the world, under whatever the camera hangs from
            const CameraSettings settings = scene.camera(cameraEntity);
            camera.position = transform.position;
            camera.target = transform.position + transform.forward();
            camera.up = transform.up();
            camera.fovY = settings.fovY;
            camera.nearPlane = settings.nearPlane;
            camera.farPlane = settings.farPlane;
        }
        return camera;
    }

} // Lens::Internal
