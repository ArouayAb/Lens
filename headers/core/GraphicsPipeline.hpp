//
// Created by Arouay on 02/04/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>

namespace Lens {

    class GraphicsPipeline {
    private:
        VkPipelineLayout pipelineLayout{};
        VkPipeline graphicsPipeline{};
        VkShaderModule vertShaderModule{};
        VkShaderModule fragShaderModule{};
        VkDevice* device;
        VkRenderPass* renderPass;

        VkShaderModule createShaderModule(const std::vector<char>& code);
        void createGraphicsPipeline();
    public:
        GraphicsPipeline(VkDevice *device, VkRenderPass *renderPass);
        ~GraphicsPipeline();

        VkPipeline* getGraphicsPipeline();
    };

} // Lens
