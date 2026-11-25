#pragma once

#include <cstdint>
#include "util/Log.hpp"
#include <lens/DebugDraw.hpp>
#include <vector>

namespace Lens::Internal {

    // One end of one debug line: where it is and its colour. Two of them make a line. Must match the vertex layout of the debug pipeline.
    struct DebugVertex {
        float x, y, z;
        uint8_t r, g, b, a;
    };
    static_assert(sizeof(DebugVertex) == 16, "the debug pipeline's vertex layout assumes 16 bytes per vertex");

    // Collects the lines a game asks for during a frame. The renderer draws them and the engine clears them after the frame.
    class DebugDrawImpl final : public DebugDraw {
    public:
        // More lines than this in a frame are dropped (counted, not drawn).
        static constexpr size_t maxVertices = 65536;
        static constexpr int circleSegments = 32;

        void setEnabled(bool enabled) { enabled_ = enabled; }
        bool enabled() const override { return enabled_; }

        void clear()
        {
            LENS_LOG_BEGIN(trace, "DebugDrawImpl::clear");
            vertices_.clear();
            dropped_ = 0;
            LENS_LOG_END(trace, "DebugDrawImpl::clear");
        }
        [[nodiscard]] const std::vector<DebugVertex>& vertices() const { return vertices_; }
        [[nodiscard]] size_t droppedLines() const { return dropped_; }

        // The defaults are repeated from DebugDraw: default arguments belong to the type the function is called through.
        void line(const Vec3& from, const Vec3& to, const Color& color = Color::white()) override;
        void box(const Transform& transform, const Vec3& halfExtents, const Color& color = Color::white()) override;
        void sphere(const Vec3& center, float radius, const Color& color = Color::white()) override;
        void circle(const Vec3& center, float radius, const Vec3& normal, const Color& color = Color::white()) override;
        void axes(const Transform& transform, float length = 1.0f) override;

    private:
        bool enabled_{false};
        std::vector<DebugVertex> vertices_;
        size_t dropped_{0};
    };

} // Lens::Internal
