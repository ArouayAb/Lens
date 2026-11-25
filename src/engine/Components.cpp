#include <lens/engine/Components.hpp>

#include <glm/gtc/matrix_transform.hpp>

namespace Lens::Engine {

    glm::mat4 Transform::matrix() const
    {
        // Scale first, then rotate, then move: the usual order for a model matrix.
        return glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(rotation) * glm::scale(glm::mat4(1.0f), scale);
    }

    Transform Transform::fromMatrix(const glm::mat4& matrix)
    {
        Transform transform;
        transform.position = glm::vec3(matrix[3]);
        transform.scale = {glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])), glm::length(glm::vec3(matrix[2]))};
        // The rotation is what remains after dividing the scale out of each axis.
        const glm::mat3 rotation(glm::vec3(matrix[0]) / transform.scale.x,
                                 glm::vec3(matrix[1]) / transform.scale.y,
                                 glm::vec3(matrix[2]) / transform.scale.z);
        transform.rotation = glm::quat_cast(rotation);
        return transform;
    }

} // Lens::Engine
