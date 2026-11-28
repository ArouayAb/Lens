#include "Routes.hpp"

#include <algorithm>
#include <cmath>
#include "Scatter.hpp"

namespace Bench {

    size_t guardCount(Preset preset)
    {
        switch (preset) {
            case Preset::Low: return 12;
            case Preset::Medium: return 30;
            case Preset::High: return 48;
            case Preset::Ultra: return 64;
        }
        return 12;
    }

    size_t droneCount(Preset preset)
    {
        return guardCount(preset) / 4;
    }

    Route makeRoute(const PatrolArea& area, int points, float radius, std::mt19937& random)
    {
        Route route;
        const int n = std::max(points, 3);
        const float r = std::min({radius, (area.x1 - area.x0) * 0.5f, (area.z1 - area.z0) * 0.5f});
        const float cx = randomBetween(random, area.x0 + r, area.x1 - r);
        const float cz = randomBetween(random, area.z0 + r, area.z1 - r);
        const float turn = randomBetween(random, 0.0f, 6.2831853f);
        for (int i = 0; i < n; ++i) {
            const float angle = turn + 6.2831853f * static_cast<float>(i) / static_cast<float>(n);
            const float distance = r * randomBetween(random, 0.6f, 1.0f);
            route.points.push_back({cx + std::cos(angle) * distance, area.y, cz + std::sin(angle) * distance});
        }
        for (size_t i = 0; i < route.points.size(); ++i) {
            const Lens::Vec3 d = route.points[(i + 1) % route.points.size()] - route.points[i];
            route.length += std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        }
        return route;
    }

    OnRoute alongRoute(const Route& route, float distance)
    {
        if (route.points.size() < 2 || route.length <= 0.0f) return {route.points.empty() ? Lens::Vec3{} : route.points.front(), {1.0f, 0.0f, 0.0f}};
        float d = std::fmod(distance, route.length);
        if (d < 0.0f) d += route.length;
        for (size_t i = 0; i < route.points.size(); ++i) {
            const Lens::Vec3 a = route.points[i];
            const Lens::Vec3 b = route.points[(i + 1) % route.points.size()];
            const Lens::Vec3 v = b - a;
            const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            if (d <= len || i + 1 == route.points.size()) {
                const float t = len > 0.0f ? std::min(d / len, 1.0f) : 0.0f;
                const Lens::Vec3 dir = len > 0.0f ? Lens::Vec3{v.x / len, v.y / len, v.z / len} : Lens::Vec3{1.0f, 0.0f, 0.0f};
                return {{a.x + v.x * t, a.y + v.y * t, a.z + v.z * t}, dir};
            }
            d -= len;
        }
        return {route.points.front(), {1.0f, 0.0f, 0.0f}};
    }

} // Bench
