#pragma once

#include <glm/glm.hpp>
#include <vulkan/vulkan_core.h>
#include <array>
#include <cstddef>

namespace Lens::Rhi::Vulkan {

    struct Vertex {
        glm::vec2 pos;
        glm::vec3 color;

        // Tells the pipeline how big one vertex is and that the buffer holds one vertex after another.
        static VkVertexInputBindingDescription getBindingDescription() {
            VkVertexInputBindingDescription bindingDescription{};
            bindingDescription.binding = 0;
            bindingDescription.stride = sizeof(Vertex);
            bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
            return bindingDescription;
        }

        // Tells the pipeline where each shader input (location 0, 1) lives inside a vertex.
        static std::array<VkVertexInputAttributeDescription, 2> getAttributeDescription() {
            std::array<VkVertexInputAttributeDescription, 2> attributeDescription{};
            attributeDescription[0].binding = 0;
            attributeDescription[0].location = 0;
            attributeDescription[0].format = VK_FORMAT_R32G32_SFLOAT;
            attributeDescription[0].offset = offsetof(Vertex, pos);

            attributeDescription[1].binding = 0;
            attributeDescription[1].location = 1;
            attributeDescription[1].format = VK_FORMAT_R32G32B32_SFLOAT;
            attributeDescription[1].offset = offsetof(Vertex, color);
            return attributeDescription;
        }
    };

} // Lens::Rhi::Vulkan
