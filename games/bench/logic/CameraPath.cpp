#include "CameraPath.hpp"

#include <algorithm>
#include <stdexcept>

namespace Bench {

    namespace {

        // Catmull-Rom through p1 and p2 (p0 and p3 are the neighbours that shape the curve), u from 0 to 1.
        template<typename T>
        T spline(const T& p0, const T& p1, const T& p2, const T& p3, float u)
        {
            const float u2 = u * u;
            const float u3 = u2 * u;
            return (p1 * 2.0f + (p2 - p0) * u + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * u2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * u3) * 0.5f;
        }

    } // namespace

    CameraPath::CameraPath(std::vector<CameraKey> keys) : keys_(std::move(keys))
    {
        if (keys_.empty()) throw std::invalid_argument("a camera path needs at least one key");
        std::stable_sort(keys_.begin(), keys_.end(), [](const CameraKey& a, const CameraKey& b) { return a.time < b.time; });
    }

    float CameraPath::duration() const
    {
        return keys_.back().time;
    }

    CameraPose CameraPath::at(float time) const
    {
        if (time <= keys_.front().time || keys_.size() == 1) return {keys_.front().position, keys_.front().target, keys_.front().fovDegrees};
        if (time >= keys_.back().time) return {keys_.back().position, keys_.back().target, keys_.back().fovDegrees};
        size_t next = 1;
        while (keys_[next].time < time) ++next;
        const size_t i1 = next - 1;
        const size_t i2 = next;
        const size_t i0 = i1 > 0 ? i1 - 1 : i1;
        const size_t i3 = i2 + 1 < keys_.size() ? i2 + 1 : i2;
        const float span = keys_[i2].time - keys_[i1].time;
        const float u = span > 0.0f ? (time - keys_[i1].time) / span : 1.0f;
        const CameraKey& a = keys_[i0];
        const CameraKey& b = keys_[i1];
        const CameraKey& c = keys_[i2];
        const CameraKey& d = keys_[i3];
        return {spline(a.position, b.position, c.position, d.position, u), spline(a.target, b.target, c.target, d.target, u), spline(a.fovDegrees, b.fovDegrees, c.fovDegrees, d.fovDegrees, u)};
    }

} // Bench
