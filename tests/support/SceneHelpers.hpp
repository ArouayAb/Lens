#pragma once

// Small helpers for building scenes in tests of the internals.

#include "engine/SceneImpl.hpp"

namespace LensTest {

    using namespace Lens;
    using namespace Lens::Internal;

    // A point light at a position, on an entity of its own.
    inline Entity addPointLight(SceneImpl& scene, const Vec3& position, const PointLight& light)
    {
        const Entity entity = scene.createEntity("Lamp");
        scene.transform(entity).position = position;
        scene.setPointLight(entity, light);
        return entity;
    }

} // namespace LensTest
