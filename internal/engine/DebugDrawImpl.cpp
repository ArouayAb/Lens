#include "engine/DebugDrawImpl.hpp"
#include "util/Log.hpp"

#include <array>
#include <cmath>

namespace Lens::Internal {

    void DebugDrawImpl::line(const Vec3& from, const Vec3& to, const Color& color)
    {
        LENS_LOG_BEGIN(trace, "DebugDrawImpl::line", from, to, color);
        if (!enabled_) {
            LENS_RETURN_VOID(trace, "DebugDrawImpl::line");
        }
        if (vertices_.size() + 2 > maxVertices) {
            ++dropped_;
            LENS_RETURN_VOID(trace, "DebugDrawImpl::line");
        }
        const auto bytes = color.toBytes();
        vertices_.push_back({from.x, from.y, from.z, bytes[0], bytes[1], bytes[2], bytes[3]});
        vertices_.push_back({to.x, to.y, to.z, bytes[0], bytes[1], bytes[2], bytes[3]});
        LENS_LOG_END(trace, "DebugDrawImpl::line");
    }

    void DebugDrawImpl::box(const Transform& transform, const Vec3& halfExtents, const Color& color)
    {
        LENS_LOG_BEGIN(trace, "DebugDrawImpl::box", transform, halfExtents, color);
        if (!enabled_) {
            LENS_RETURN_VOID(trace, "DebugDrawImpl::box");
        }
        // The eight corners, as bits: bit 0 is x, bit 1 is y, bit 2 is z (0 = low side, 1 = high side).
        const Mat4 matrix = transform.matrix();
        std::array<Vec3, 8> corners;
        for (int i = 0; i < 8; ++i) {
            const Vec3 local{(i & 1) ? halfExtents.x : -halfExtents.x, (i & 2) ? halfExtents.y : -halfExtents.y, (i & 4) ? halfExtents.z : -halfExtents.z};
            corners[static_cast<size_t>(i)] = (matrix * Vec4{local, 1.0f}).xyz();
        }
        // An edge joins two corners that differ in exactly one bit: 12 of them.
        for (int i = 0; i < 8; ++i) {
            for (int bit = 1; bit <= 4; bit <<= 1) {
                if ((i & bit) == 0) line(corners[static_cast<size_t>(i)], corners[static_cast<size_t>(i | bit)], color);
            }
        }
        LENS_LOG_END(trace, "DebugDrawImpl::box");
    }

    void DebugDrawImpl::circle(const Vec3& center, float radius, const Vec3& normal, const Color& color)
    {
        LENS_LOG_BEGIN(trace, "DebugDrawImpl::circle", center, radius, normal, color);
        if (!enabled_ || lengthSquared(normal) == 0.0f) {
            LENS_RETURN_VOID(trace, "DebugDrawImpl::circle");
        }
        // Two directions in the plane: perpendicular to the normal and to each other.
        const Vec3 n = normalize(normal);
        const Vec3 helper = std::abs(n.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
        const Vec3 u = normalize(cross(n, helper));
        const Vec3 v = cross(n, u);

        constexpr float turn = 6.2831853f;
        Vec3 previous = center + u * radius;
        for (int i = 1; i <= circleSegments; ++i) {
            const float angle = turn * static_cast<float>(i) / static_cast<float>(circleSegments);
            const Vec3 next = center + (u * std::cos(angle) + v * std::sin(angle)) * radius;
            line(previous, next, color);
            previous = next;
        }
        LENS_LOG_END(trace, "DebugDrawImpl::circle");
    }

    void DebugDrawImpl::sphere(const Vec3& center, float radius, const Color& color)
    {
        LENS_LOG_BEGIN(trace, "DebugDrawImpl::sphere", center, radius, color);
        circle(center, radius, {1.0f, 0.0f, 0.0f}, color);
        circle(center, radius, {0.0f, 1.0f, 0.0f}, color);
        circle(center, radius, {0.0f, 0.0f, 1.0f}, color);
        LENS_LOG_END(trace, "DebugDrawImpl::sphere");
    }

    void DebugDrawImpl::axes(const Transform& transform, float length)
    {
        LENS_LOG_BEGIN(trace, "DebugDrawImpl::axes", transform, length);
        line(transform.position, transform.position + transform.right() * length, Color::red());
        line(transform.position, transform.position + transform.up() * length, Color::green());
        line(transform.position, transform.position - transform.forward() * length, Color::blue()); // +Z is "backwards": the camera looks along -Z
        LENS_LOG_END(trace, "DebugDrawImpl::axes");
    }

} // Lens::Internal
