//
// Created by Arouay on 30/03/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include "Debug.hpp"

namespace Lens {

    class Instance {
    private:
        VkApplicationInfo appInfo{};
        VkInstance instance{};

        void init();
    public:
        Instance();
        ~Instance();

        [[nodiscard]]
        VkInstance* getInstance();
    };

} // Lens
