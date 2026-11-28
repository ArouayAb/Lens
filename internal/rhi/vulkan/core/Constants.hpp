//
// Created by Arouay on 30/03/2023.
//

#pragma once
namespace Lens::Rhi::Vulkan::constants {

    #ifdef NDEBUG
            inline constexpr bool enable_Validation_Layers = false;
    #else
            inline constexpr bool enable_Validation_Layers = true;
    #endif
    }
