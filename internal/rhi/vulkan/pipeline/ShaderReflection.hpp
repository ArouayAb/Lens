#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "rhi/Types.hpp"

namespace Lens::Rhi::Vulkan {

    // What the C++ side promises a pair of shaders: the vertex inputs it feeds, the resources it binds and the size of the push constants.
    struct ExpectedVertexInput {
        uint32_t location;
        uint32_t components; // 1 to 4 numbers: a float, vec2, vec3 or vec4
    };

    struct ExpectedBinding {
        uint32_t set;
        uint32_t binding;
        BindingType type;
        ShaderStage stages;     // the stages that can see it
        uint32_t blockSize{0};  // for a uniform buffer: the size in bytes of the C++ struct written into it; 0 = not checked
    };

    struct ShaderInterface {
        std::vector<ExpectedVertexInput> vertexInputs;
        std::vector<ExpectedBinding> bindings;
        uint32_t pushConstantSize{0};
    };

    // Reads the compiled vertex and fragment shader (SPIR-V words) and checks that they fit what the C++ side provides, so a mistake shows up
    // as a clear error when the pipeline is made, instead of as a wrong picture or a validation message later:
    //   - every vertex input of the shader has an attribute at that location in the vertex layout, with the same number of components;
    //   - every output of the vertex shader that the fragment shader reads exists, with the same number of components;
    //   - every resource the shaders use is bound at that set and binding, with the same kind, visible to the stage that uses it, and a uniform
    //     block has the size of the C++ struct;
    //   - the push constant block has the size of the push constants the pipeline was made with.
    // Throws std::runtime_error naming `shaderName` and the problem. Needs no GPU.
    void validateShaderInterface(const std::string& shaderName, const std::vector<uint32_t>& vertexSpirv,
                                 const std::vector<uint32_t>& fragmentSpirv, const ShaderInterface& expected);

} // Lens::Rhi::Vulkan
