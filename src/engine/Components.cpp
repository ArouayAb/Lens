#include <lens/engine/Components.hpp>

namespace Lens::Engine {

    Mat4 Transform::matrix() const
    {
        // Scale first, then rotate, then move: the usual order for a model matrix (the rightmost applies first).
        return Mat4::translation(position) * Mat4::rotation(rotation) * Mat4::scaling(scale);
    }

    Transform Transform::fromMatrix(const Mat4& matrix)
    {
        const Vec3 xAxis = matrix[0].xyz();
        const Vec3 yAxis = matrix[1].xyz();
        const Vec3 zAxis = matrix[2].xyz();

        Transform transform;
        transform.position = matrix[3].xyz();
        transform.scale = {length(xAxis), length(yAxis), length(zAxis)};
        // The rotation is what remains after dividing the scale out of each axis.
        transform.rotation = Quat::fromAxes(xAxis / transform.scale.x, yAxis / transform.scale.y, zAxis / transform.scale.z);
        return transform;
    }

} // Lens::Engine
