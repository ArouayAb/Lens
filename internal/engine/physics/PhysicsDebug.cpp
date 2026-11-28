#include "engine/physics/PhysicsDebug.hpp"

#include "engine/physics/PhysicsShapes.hpp"

namespace Lens::Internal {

    void drawColliders(const SceneImpl& scene, DebugDrawImpl& debug)
    {
        const Color solid = Color::fromHex(0x3CDC6E);
        const Color trigger = Color::fromHex(0xFFD23C);
        for (const auto [handle, collider] : scene.registry().view<const Collider>().each()) {
            const Shape shape = makeShape(collider, scene.worldMatrixOf(handle));
            const Color color = collider.trigger ? trigger : solid;
            switch (shape.kind) {
                case ColliderShape::Box: {
                    Transform place;
                    place.position = shape.center;
                    place.rotation = Quat::fromAxes(shape.axis[0], shape.axis[1], shape.axis[2]);
                    debug.box(place, shape.half, color);
                    break;
                }
                case ColliderShape::Sphere:
                    debug.sphere(shape.center, shape.radius, color);
                    break;
                case ColliderShape::Capsule: {
                    // A sphere at each end, and four lines between them along the sides.
                    debug.sphere(shape.a, shape.radius, color);
                    debug.sphere(shape.b, shape.radius, color);
                    const Vec3 side1 = shape.axis[0] * shape.radius;
                    const Vec3 side2 = shape.axis[2] * shape.radius;
                    for (const Vec3& offset : {side1, side1 * -1.0f, side2, side2 * -1.0f}) debug.line(shape.a + offset, shape.b + offset, color);
                    break;
                }
            }
        }
    }

} // Lens::Internal
