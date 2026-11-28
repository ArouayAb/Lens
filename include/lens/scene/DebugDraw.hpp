#pragma once

#include <lens/scene/Components.hpp>
#include <lens/core/Color.hpp>
#include <lens/core/Math.hpp>

namespace Lens {

    // Lines, boxes and circles you can draw over the world for one frame, to see what the game is doing: where things are, how big
    // their collision shapes are, which way something points. Everything you draw is shown for the next frame only, so call these every
    // frame for as long as you want to see them:
    //
    //     engine->debug().sphere(enemy.position, 2.0f, Lens::Color::red());   // its field of view, this frame
    //
    // Shapes are drawn in world space, with the camera's view, depth tested against the scene (but they do not hide anything).
    // Colours are as you see them (sRGB), like Color::red() or Color::fromHex(0xFF8000).
    //
    // It is a developer tool: nothing is shown, and the functions do nothing, unless settings().developer.enabled and
    // settings().developer.debugDraw are both true. Check enabled() to skip work you only do for the drawing.
    class DebugDraw {
    public:
        [[nodiscard]] virtual bool enabled() const = 0;

        virtual void line(const Vec3& from, const Vec3& to, const Color& color = Color::white()) = 0;

        // A box with its centre at transform.position, turned by transform.rotation, scaled by transform.scale; `halfExtents` is half
        // of its size along each of its own axes before scaling.
        virtual void box(const Transform& transform, const Vec3& halfExtents, const Color& color = Color::white()) = 0;

        // Three circles, one around each axis.
        virtual void sphere(const Vec3& center, float radius, const Color& color = Color::white()) = 0;

        // A circle in the plane through `center` that is perpendicular to `normal`.
        virtual void circle(const Vec3& center, float radius, const Vec3& normal, const Color& color = Color::white()) = 0;

        // Three lines along the axes of the transform, of the given length: red for X, green for Y, blue for Z.
        virtual void axes(const Transform& transform, float length = 1.0f) = 0;

        // A box that is not turned: the lowest and the highest corner.
        void boxBetween(const Vec3& low, const Vec3& high, const Color& color = Color::white())
        {
            Transform transform;
            transform.position = (low + high) * 0.5f;
            box(transform, (high - low) * 0.5f, color);
        }

        // A small cross at a point, for marking where something is.
        void point(const Vec3& position, float size = 0.1f, const Color& color = Color::white())
        {
            line(position - Vec3{size, 0.0f, 0.0f}, position + Vec3{size, 0.0f, 0.0f}, color);
            line(position - Vec3{0.0f, size, 0.0f}, position + Vec3{0.0f, size, 0.0f}, color);
            line(position - Vec3{0.0f, 0.0f, size}, position + Vec3{0.0f, 0.0f, size}, color);
        }

    protected:
        ~DebugDraw() = default; // owned by the Engine
    };

} // Lens
