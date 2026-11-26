#include "rhi/vulkan/ShaderReflection.hpp"
#include "util/Log.hpp"

#include <spirv_reflect.h>
#include <format>
#include <map>
#include <memory>
#include <stdexcept>

namespace Lens::Rhi::Vulkan {

    namespace {

        // Owns a reflected shader module.
        class Module {
        public:
            Module(const std::string& shaderName, const char* stage, const std::vector<uint32_t>& spirv)
            {
                LENS_LOG_BEGIN(debug, "Module::Module", shaderName, stage, spirv);
                // The reflection library trusts the header of what it is given (it reads past a short buffer), so what is not a SPIR-V module is refused first.
                constexpr size_t headerWords = 5;
                constexpr uint32_t magicNumber = 0x07230203;
                if (spirv.size() < headerWords || spirv[0] != magicNumber
                    || spvReflectCreateShaderModule(spirv.size() * sizeof(uint32_t), spirv.data(), &module_) != SPV_REFLECT_RESULT_SUCCESS) {
                    throw std::runtime_error(std::format("Shader '{}': the {} shader could not be read for checking", shaderName, stage));
                }
                LENS_LOG_END(debug, "Module::Module");
            }
            ~Module() {
                LENS_LOG_BEGIN(debug, "Module::~Module"); spvReflectDestroyShaderModule(&module_);  LENS_LOG_END(debug, "Module::~Module"); }
            Module(const Module&) = delete;
            Module& operator=(const Module&) = delete;

            [[nodiscard]] SpvReflectShaderModule* get() {
                LENS_LOG_BEGIN(debug, "Module::get"); LENS_RETURN(debug, "Module::get", &module_); }

        private:
            SpvReflectShaderModule module_{};
        };

        uint32_t components(const SpvReflectInterfaceVariable& variable)
        {
            LENS_LOG_BEGIN(debug, "components", variable);
            const SpvReflectTypeDescription* type = variable.type_description;
            if (type != nullptr && (type->type_flags & SPV_REFLECT_TYPE_FLAG_VECTOR) != 0) {
                LENS_RETURN(debug, "components", type->traits.numeric.vector.component_count);
            }
            { LENS_LOG_END(debug, "components", 1); return 1; } // a single number
        }

        std::string typeName(uint32_t count)
        {
            LENS_LOG_BEGIN(debug, "typeName", count);
            LENS_RETURN(debug, "typeName", count == 1 ? "float" : std::format("vec{}", count));
        }

        bool isBuiltIn(const SpvReflectInterfaceVariable& variable)
        {
            LENS_LOG_BEGIN(debug, "isBuiltIn", variable);
            LENS_RETURN(debug, "isBuiltIn", (variable.decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN) != 0);
        }

        template<typename Item, typename Enumerate>
        std::vector<Item*> listOf(Enumerate enumerate, SpvReflectShaderModule* module)
        {
            LENS_LOG_BEGIN(debug, "listOf");
            uint32_t count = 0;
            enumerate(module, &count, nullptr);
            std::vector<Item*> items(count);
            if (count > 0) enumerate(module, &count, items.data());
            { LENS_LOG_END(debug, "listOf", items); return items; }
        }

        std::vector<SpvReflectInterfaceVariable*> inputsOf(Module& module)
        {
            LENS_LOG_BEGIN(debug, "inputsOf", module);
            LENS_RETURN(debug, "inputsOf", listOf<SpvReflectInterfaceVariable>(spvReflectEnumerateInputVariables, module.get()));
        }

        std::vector<SpvReflectInterfaceVariable*> outputsOf(Module& module)
        {
            LENS_LOG_BEGIN(debug, "outputsOf", module);
            LENS_RETURN(debug, "outputsOf", listOf<SpvReflectInterfaceVariable>(spvReflectEnumerateOutputVariables, module.get()));
        }

        std::vector<SpvReflectDescriptorBinding*> bindingsOf(Module& module)
        {
            LENS_LOG_BEGIN(debug, "bindingsOf", module);
            LENS_RETURN(debug, "bindingsOf", listOf<SpvReflectDescriptorBinding>(spvReflectEnumerateDescriptorBindings, module.get()));
        }

        std::vector<SpvReflectBlockVariable*> pushConstantsOf(Module& module)
        {
            LENS_LOG_BEGIN(debug, "pushConstantsOf", module);
            LENS_RETURN(debug, "pushConstantsOf", listOf<SpvReflectBlockVariable>(spvReflectEnumeratePushConstantBlocks, module.get()));
        }

        const char* kindName(BindingType type)
        {
            LENS_LOG_BEGIN(debug, "kindName", type);
            LENS_RETURN(debug, "kindName", type == BindingType::UniformBuffer ? "a uniform buffer" : "a sampled texture");
        }

        // Checks the resources one stage uses against what the pipeline binds.
        void checkBindings(const std::string& shaderName, const char* stage, ShaderStage stageFlag, Module& module, const ShaderInterface& expected)
        {
            LENS_LOG_BEGIN(debug, "checkBindings", shaderName, stage, stageFlag, module, expected);
            for (const SpvReflectDescriptorBinding* used : bindingsOf(module)) {
                const std::string where = std::format("set {} binding {} ('{}')", used->set, used->binding, used->name != nullptr ? used->name : "");

                const ExpectedBinding* found = nullptr;
                for (const ExpectedBinding& candidate : expected.bindings) {
                    if (candidate.set == used->set && candidate.binding == used->binding) found = &candidate;
                }
                if (found == nullptr) {
                    throw std::runtime_error(std::format("Shader '{}': the {} shader uses {}, but the pipeline has no resource bound there", shaderName, stage, where));
                }

                const bool shaderUniform = used->descriptor_type == SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                const bool shaderTexture = used->descriptor_type == SPV_REFLECT_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                if ((found->type == BindingType::UniformBuffer && !shaderUniform) || (found->type == BindingType::SampledTexture && !shaderTexture)) {
                    throw std::runtime_error(std::format("Shader '{}': {} is {} in the pipeline, but the {} shader declares something else there", shaderName,
                                                         where, kindName(found->type), stage));
                }
                if (!hasFlag(found->stages, stageFlag)) {
                    throw std::runtime_error(std::format("Shader '{}': {} is used by the {} shader, but the pipeline does not make it visible to that stage", shaderName,
                                                         where, stage));
                }
                if (shaderUniform && found->blockSize != 0 && used->block.size != found->blockSize) {
                    throw std::runtime_error(std::format("Shader '{}': the uniform block at {} is {} bytes in the {} shader, but the C++ struct written into it is {} bytes",
                                                         shaderName, where, used->block.size, stage, found->blockSize));
                }
            }
            LENS_LOG_END(debug, "checkBindings");
        }

        void checkPushConstants(const std::string& shaderName, const char* stage, Module& module, const ShaderInterface& expected)
        {
            LENS_LOG_BEGIN(debug, "checkPushConstants", shaderName, stage, module, expected);
            for (const SpvReflectBlockVariable* block : pushConstantsOf(module)) {
                if (expected.pushConstantSize == 0) {
                    throw std::runtime_error(std::format("Shader '{}': the {} shader has push constants ({} bytes), but the pipeline was made without any", shaderName, stage, block->size));
                }
                if (block->size != expected.pushConstantSize) {
                    throw std::runtime_error(std::format("Shader '{}': the push constants are {} bytes in the {} shader, but the C++ struct sent with them is {} bytes",
                                                         shaderName, block->size, stage, expected.pushConstantSize));
                }
            }
            LENS_LOG_END(debug, "checkPushConstants");
        }

    } // namespace

    void validateShaderInterface(const std::string& shaderName, const std::vector<uint32_t>& vertexSpirv,
                                 const std::vector<uint32_t>& fragmentSpirv, const ShaderInterface& expected)
    {
        LENS_LOG_BEGIN(debug, "validateShaderInterface", shaderName, vertexSpirv, fragmentSpirv, expected);
        Module vertex(shaderName, "vertex", vertexSpirv);
        Module fragment(shaderName, "fragment", fragmentSpirv);

        // 1. What the vertex shader reads must be in the vertex layout.
        for (const SpvReflectInterfaceVariable* input : inputsOf(vertex)) {
            if (isBuiltIn(*input)) continue;
            const ExpectedVertexInput* provided = nullptr;
            for (const ExpectedVertexInput& candidate : expected.vertexInputs) {
                if (candidate.location == input->location) provided = &candidate;
            }
            const std::string what = std::format("input location {} ('{}', {})", input->location, input->name != nullptr ? input->name : "", typeName(components(*input)));
            if (provided == nullptr) {
                throw std::runtime_error(std::format("Shader '{}': the vertex shader reads {}, but the vertex layout has no attribute at that location", shaderName, what));
            }
            if (provided->components != components(*input)) {
                throw std::runtime_error(std::format("Shader '{}': the vertex shader reads {}, but the vertex layout gives {} number(s) there", shaderName, what, provided->components));
            }
        }

        // 2. What the fragment shader reads must be written by the vertex shader.
        std::map<uint32_t, uint32_t> written; // location -> number of components
        for (const SpvReflectInterfaceVariable* output : outputsOf(vertex)) {
            if (!isBuiltIn(*output)) written[output->location] = components(*output);
        }
        for (const SpvReflectInterfaceVariable* input : inputsOf(fragment)) {
            if (isBuiltIn(*input)) continue;
            const auto found = written.find(input->location);
            if (found == written.end()) {
                throw std::runtime_error(std::format("Shader '{}': the fragment shader reads input location {} ('{}'), but the vertex shader does not write it", shaderName,
                                                     input->location, input->name != nullptr ? input->name : ""));
            }
            if (found->second != components(*input)) {
                throw std::runtime_error(std::format("Shader '{}': location {} is a {} in the vertex shader but a {} in the fragment shader", shaderName, input->location,
                                                     typeName(found->second), typeName(components(*input))));
            }
        }

        // 3. Resources and push constants.
        checkBindings(shaderName, "vertex", ShaderStage::Vertex, vertex, expected);
        checkBindings(shaderName, "fragment", ShaderStage::Fragment, fragment, expected);
        checkPushConstants(shaderName, "vertex", vertex, expected);
        checkPushConstants(shaderName, "fragment", fragment, expected);
        LENS_LOG_END(debug, "validateShaderInterface");
    }

} // Lens::Rhi::Vulkan
