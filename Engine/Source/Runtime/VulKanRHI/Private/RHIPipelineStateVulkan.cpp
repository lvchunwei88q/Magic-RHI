#include "RHIPipelineStateVulkan.h"
#include "RHIRootSignatureVulKan.h"
#include "RHIVulKan.h"
#include "RHIFormatVulkan.h"

#include <Common/Checker.h>

#include <map>
#include <string>

namespace RHI
{
    /**
     * @brief Translated vertex input state.
     *
     * Owns the binding/attribute arrays, because VkPipelineVertexInputStateCreateInfo only
     * stores pointers into them. Keep this object alive until vkCreateGraphicsPipelines has
     * returned, and never copy it (the CreateInfo would keep pointing at the old arrays).
     */
    struct VertexInputStateVulkan
    {
        std::vector<VkVertexInputBindingDescription>   Bindings;
        std::vector<VkVertexInputAttributeDescription> Attributes;
        VkPipelineVertexInputStateCreateInfo           CreateInfo{};

        VertexInputStateVulkan() = default;
        VertexInputStateVulkan(const VertexInputStateVulkan&) = delete;
        VertexInputStateVulkan& operator=(const VertexInputStateVulkan&) = delete;

        /**
         * @brief Point CreateInfo at the current arrays and fill the counts.
         *        Must be called after Bindings/Attributes have been populated.
         */
        void RefreshCreateInfo()
        {
            CreateInfo = {};
            CreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
            CreateInfo.vertexBindingDescriptionCount   = static_cast<uint32_t>(Bindings.size());
            CreateInfo.pVertexBindingDescriptions      = Bindings.empty() ? nullptr : Bindings.data();
            CreateInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(Attributes.size());
            CreateInfo.pVertexAttributeDescriptions    = Attributes.empty() ? nullptr : Attributes.data();
        }

        void Clear()
        {
            Bindings.clear();
            Attributes.clear();
            CreateInfo = {};
        }
    };

    namespace
    {
        // ---- Fixed-function state conversion ----
        // RHICompareFunc orders its values exactly like VkCompareOp (NEVER = 0 ... ALWAYS = 7).
        VkCompareOp ToVkCompareOp(RHICompareFunc func)
        {
            switch (func)
            {
            case RHICompareFunc::Never:        return VK_COMPARE_OP_NEVER;
            case RHICompareFunc::Less:         return VK_COMPARE_OP_LESS;
            case RHICompareFunc::Equal:        return VK_COMPARE_OP_EQUAL;
            case RHICompareFunc::LessEqual:    return VK_COMPARE_OP_LESS_OR_EQUAL;
            case RHICompareFunc::Greater:      return VK_COMPARE_OP_GREATER;
            case RHICompareFunc::NotEqual:     return VK_COMPARE_OP_NOT_EQUAL;
            case RHICompareFunc::GreaterEqual: return VK_COMPARE_OP_GREATER_OR_EQUAL;
            case RHICompareFunc::Always:       return VK_COMPARE_OP_ALWAYS;
            default:                           return VK_COMPARE_OP_ALWAYS;
            }
        }

        VkStencilOp ToVkStencilOp(RHIStencilOp op)
        {
            switch (op)
            {
            case RHIStencilOp::Keep:              return VK_STENCIL_OP_KEEP;
            case RHIStencilOp::Zero:              return VK_STENCIL_OP_ZERO;
            case RHIStencilOp::Replace:           return VK_STENCIL_OP_REPLACE;
            case RHIStencilOp::IncrementSaturate: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
            case RHIStencilOp::DecrementSaturate: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
            case RHIStencilOp::Invert:            return VK_STENCIL_OP_INVERT;
            case RHIStencilOp::Increment:         return VK_STENCIL_OP_INCREMENT_AND_WRAP;
            case RHIStencilOp::Decrement:         return VK_STENCIL_OP_DECREMENT_AND_WRAP;
            default:                              return VK_STENCIL_OP_KEEP;
            }
        }

        VkBlendFactor ToVkBlendFactor(RHIBlendFactor factor)
        {
            switch (factor)
            {
            case RHIBlendFactor::Zero:             return VK_BLEND_FACTOR_ZERO;
            case RHIBlendFactor::One:              return VK_BLEND_FACTOR_ONE;
            case RHIBlendFactor::SrcColor:         return VK_BLEND_FACTOR_SRC_COLOR;
            case RHIBlendFactor::InvSrcColor:      return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
            case RHIBlendFactor::SrcAlpha:         return VK_BLEND_FACTOR_SRC_ALPHA;
            case RHIBlendFactor::InvSrcAlpha:      return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            case RHIBlendFactor::DestAlpha:        return VK_BLEND_FACTOR_DST_ALPHA;
            case RHIBlendFactor::InvDestAlpha:     return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
            case RHIBlendFactor::DestColor:        return VK_BLEND_FACTOR_DST_COLOR;
            case RHIBlendFactor::InvDestColor:     return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
            case RHIBlendFactor::SrcAlphaSaturate: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
            case RHIBlendFactor::BlendFactor:      return VK_BLEND_FACTOR_CONSTANT_COLOR;
            case RHIBlendFactor::InvBlendFactor:   return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
            case RHIBlendFactor::Src1Color:        return VK_BLEND_FACTOR_SRC1_COLOR;
            case RHIBlendFactor::InvSrc1Color:     return VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
            case RHIBlendFactor::Src1Alpha:        return VK_BLEND_FACTOR_SRC1_ALPHA;
            case RHIBlendFactor::InvSrc1Alpha:     return VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
            default:                               return VK_BLEND_FACTOR_ONE;
            }
        }

        VkBlendOp ToVkBlendOp(RHIBlendOp op)
        {
            switch (op)
            {
            case RHIBlendOp::Add:             return VK_BLEND_OP_ADD;
            case RHIBlendOp::Subtract:        return VK_BLEND_OP_SUBTRACT;
            case RHIBlendOp::ReverseSubtract: return VK_BLEND_OP_REVERSE_SUBTRACT;
            case RHIBlendOp::Min:             return VK_BLEND_OP_MIN;
            case RHIBlendOp::Max:             return VK_BLEND_OP_MAX;
            default:                          return VK_BLEND_OP_ADD;
            }
        }

        VkStencilOpState ToVkStencilOpState(const StencilOpDesc& desc, uint32_t compareMask, uint32_t writeMask)
        {
            VkStencilOpState state{};
            state.failOp      = ToVkStencilOp(desc.StencilFailOp);
            state.passOp      = ToVkStencilOp(desc.StencilPassOp);
            state.depthFailOp = ToVkStencilOp(desc.StencilDepthFailOp);
            state.compareOp   = ToVkCompareOp(desc.StencilFunc);
            state.compareMask = compareMask;
            state.writeMask   = writeMask;
            state.reference   = 0;           // supplied at runtime by vkCmdSetStencilReference
            return state;
        }

        VkPipelineColorBlendAttachmentState ToVkColorBlendAttachment(const RenderTargetBlendDesc& desc)
        {
            VkPipelineColorBlendAttachmentState attachment{};
            attachment.blendEnable         = desc.BlendEnable ? VK_TRUE : VK_FALSE;
            attachment.srcColorBlendFactor = ToVkBlendFactor(desc.SrcColorBlendFactor);
            attachment.dstColorBlendFactor = ToVkBlendFactor(desc.DestColorBlendFactor);
            attachment.colorBlendOp        = ToVkBlendOp(desc.ColorBlendOp);
            attachment.srcAlphaBlendFactor = ToVkBlendFactor(desc.SrcAlphaBlendFactor);
            attachment.dstAlphaBlendFactor = ToVkBlendFactor(desc.DestAlphaBlendFactor);
            attachment.alphaBlendOp        = ToVkBlendOp(desc.AlphaBlendOp);
            // RHIColorWriteMask uses the same R/G/B/A bit order as VkColorComponentFlagBits
            attachment.colorWriteMask      = static_cast<VkColorComponentFlags>(desc.ColorWriteMask);
            return attachment;
        }

        /**
        * @brief Convert D3D-style input layouts to Vulkan binding/attribute descriptions.
        *
        * - Each different InputSlot corresponds to a VkVertexInputBindingDescription.
        * - The stride is the maximum (offset + element size) seen in that slot.
        * - InputElementDesc::APPEND_ALIGNED_ELEMENT accumulates in each slot, starting from 0.
        * - Vertex data maps to VK_VERTEX_INPUT_RATE_VERTEX, instance data maps to VK_VERTEX_INPUT_RATE_INSTANCE, using InstanceDataStepRate as the divisor.
        * - Attribute locations follow the order of declaration in the array. DXC assigns SPIR-V input locations in the order of shader declarations, so the caller must list elements in the same order as the vertex shader input signature.
        */
        bool BuildVertexInputState(const GraphicsPipelineStateDesc& desc, VertexInputStateVulkan& outState)
        {
            outState.Clear();

            if (desc.NumInputElements == 0)
            {
                outState.RefreshCreateInfo();
                return true;
            }

            if (desc.pInputElementDesc == nullptr)
            {
                ThrowErrorMessage("RHIPipelineStateVulkan: NumInputElements is non-zero but pInputElementDesc is null");
                return false;
            }

            struct SlotState
            {
                uint32_t            RunningOffset = 0;   // Offset used by APPEND_ALIGNED_ELEMENT
                uint32_t            Stride        = 0;   // Largest extent seen in this slot
                uint32_t            StepRate      = 0;
                InputClassification Classification = InputClassification::PerVertexData;
                bool                bHasClassification = false;
            };

            std::map<uint32_t, SlotState> slots;
            outState.Attributes.reserve(desc.NumInputElements);

            for (uint32_t i = 0; i < desc.NumInputElements; ++i)
            {
                const InputElementDesc& element = desc.pInputElementDesc[i];

                if (element.SemanticName == nullptr || element.SemanticName[0] == '\0')
                {
                    ThrowErrorMessage("RHIPipelineStateVulkan: input element " + std::to_string(i)
                        + " has an empty semantic name");
                    return false;
                }

                const VkFormat format = ToVkFormat(element.Format);
                if (format == VK_FORMAT_UNDEFINED)
                {
                    ThrowErrorMessage("RHIPipelineStateVulkan: input element '" + std::string(element.SemanticName)
                        + "' uses a format with no Vulkan equivalent");
                    return false;
                }

                // Vertex inputs always describe individual components, so block-compressed
                // formats (which report 0 bytes per pixel) are rejected here.
                const uint32_t elementSize = GetTextureFormatBytesPerPixel(element.Format);
                if (elementSize == 0)
                {
                    ThrowErrorMessage("RHIPipelineStateVulkan: input element '" + std::string(element.SemanticName)
                        + "' uses a format that cannot be used as vertex input");
                    return false;
                }

                SlotState& slot = slots[element.InputSlot];

                // Classification must be consistent inside a slot; D3D12 has the same rule.
                InputClassification classification = element.InputSlotClass;
                if (classification != InputClassification::PerVertexData &&
                    classification != InputClassification::PerInstanceData)
                {
                    // InputElementDesc::InputSlotClass Any matching read mode
                    ThrowErrorMessage("RHIPipelineStateVulkan: input element '" + std::string(element.SemanticName)
                        + "' uses an invalid InputSlotClass");
                    return false;
                }

                if (slot.bHasClassification && slot.Classification != classification)
                {
                    ThrowErrorMessage("RHIPipelineStateVulkan: input slot " + std::to_string(element.InputSlot)
                        + " mixes per-vertex and per-instance elements");
                    return false;
                }
                // Update the slot classification and mark that we've seen a classification for this slot.
                slot.Classification = classification;
                slot.bHasClassification = true;

                if (classification == InputClassification::PerInstanceData)
                {
                    if (slot.StepRate != 0 && slot.StepRate != element.InstanceDataStepRate)
                    {
                        ThrowErrorMessage("RHIPipelineStateVulkan: input slot " + std::to_string(element.InputSlot)
                            + " uses inconsistent InstanceDataStepRate values");
                        return false;
                    }
                    // Update the slot's step rate to match the element's step rate. Vulkan uses this value to determine how often to advance to the next instance data.
                    slot.StepRate = element.InstanceDataStepRate;
                }

                const uint32_t offset = (element.AlignedByteOffset == InputElementDesc::APPEND_ALIGNED_ELEMENT)
                    ? slot.RunningOffset
                    : element.AlignedByteOffset;

                // Update the running offset for APPEND_ALIGNED_ELEMENT, and update the stride if this element extends past the previous end of the slot.
                slot.RunningOffset = offset + elementSize;
                if (slot.RunningOffset > slot.Stride)
                    slot.Stride = slot.RunningOffset;

                VkVertexInputAttributeDescription attribute{};
                attribute.location = i;                       // Declaration order == SPIR-V location
                attribute.binding  = element.InputSlot;       // Binding index mirrors the D3D input slot
                attribute.format   = format;
                attribute.offset   = offset;
                outState.Attributes.push_back(attribute);
            }

            outState.Bindings.reserve(slots.size());
            for (const auto& [slotIndex, slot] : slots)
            {
                VkVertexInputBindingDescription binding{};
                binding.binding   = slotIndex;
                binding.stride    = slot.Stride;
                binding.inputRate = (slot.Classification == InputClassification::PerInstanceData)
                    ? VK_VERTEX_INPUT_RATE_INSTANCE
                    : VK_VERTEX_INPUT_RATE_VERTEX;
                outState.Bindings.push_back(binding);
            }

            outState.RefreshCreateInfo();
            return true;
        }
    }

    RHIPipelineStateVulkan::RHIPipelineStateVulkan()
    {
    }
    RHIPipelineStateVulkan::~RHIPipelineStateVulkan()
    {
        Shutdown();
    }

    bool RHIPipelineStateVulkan::Initialize(Device* device, const GraphicsPipelineStateDesc& desc)
    {
        // Reject contradictory fixed-function state before touching any Vulkan object.
        ValidateDepthStencilState(desc);

        // check params
        if (!device || !desc.pRootSignature || !desc.pVertexShader || !desc.pPixelShader)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: Device, RootSignature, VertexShader, or PixelShader is null");
            return false;
        }

        // check vulkan device
        auto vulkanDevice = SafeCast<DeviceVulKan>(device);
        auto VKDevice = vulkanDevice->GetDevice();
        if (!VKDevice)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: Device is null");
            return false;
        }

        // check root signature
        auto rootSig = SafeCast<RHIRootSignatureVulKan>(desc.pRootSignature);
        if (!rootSig->IsValid())
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: RootSignature is not a RHIRootSignatureVulKan");
            return false;
        }

        // check vertex shader
        auto vsShader = SafeCast<VertexShaderVulKan>(desc.pVertexShader);
        if (!vsShader)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: VertexShader is not a VertexShaderVulKan");
            return false;
        }

        // check vertex shader module
        VkShaderModule vertModule = vsShader->GetShaderModule();
        if (!vertModule)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: VertexShader module is null");
            return false;
        }

        VkPipelineShaderStageCreateInfo vertStageInfo{};
        vertStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        vertStageInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
        vertStageInfo.module = vertModule;
        vertStageInfo.pName = vsShader->GetEntryPoint().c_str(); 
        vertStageInfo.pSpecializationInfo = nullptr;

        // Create shader stages
        std::vector<VkPipelineShaderStageCreateInfo> shaderStages = {vertStageInfo};

        auto psShader = SafeCast<PixelShaderVulKan>(desc.pPixelShader);
        if (psShader)
        {
            // check fragment shader module
            VkShaderModule fragModule = psShader->GetShaderModule();
            if (!fragModule)
            {
                ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: PixelShader module is null");
                return false;
            }
            VkPipelineShaderStageCreateInfo fragStageInfo{};
            fragStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            fragStageInfo.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            fragStageInfo.module = fragModule;
            fragStageInfo.pName = psShader->GetEntryPoint().c_str(); 
            fragStageInfo.pSpecializationInfo = nullptr;

            // add fragment shader stage to shader stages
            shaderStages.push_back(fragStageInfo);
        }

        auto gsShader = SafeCast<GeometryShaderVulKan>(desc.pGeometryShader);
        if (gsShader)
        {
            // check geometry shader module
            VkShaderModule gsModule = gsShader->GetShaderModule();
            if (!gsModule)
            {
                ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: GeometryShader module is null");
                return false;
            }
            VkPipelineShaderStageCreateInfo gsStageInfo{};
            gsStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            gsStageInfo.stage = VK_SHADER_STAGE_GEOMETRY_BIT;
            gsStageInfo.module = gsModule;
            gsStageInfo.pName = gsShader->GetEntryPoint().c_str(); 
            gsStageInfo.pSpecializationInfo = nullptr;

            // add geometry shader stage to shader stages
            shaderStages.push_back(gsStageInfo);
        }

        auto hsShader = SafeCast<HullShaderVulKan>(desc.pHullShader);
        if (hsShader)
        {
            // check hull shader module
            VkShaderModule hsModule = hsShader->GetShaderModule();
            if (!hsModule)
            {
                ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: HullShader module is null");
                return false;
            }
            VkPipelineShaderStageCreateInfo hsStageInfo{};
            hsStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            hsStageInfo.stage = VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;
            hsStageInfo.module = hsModule;
            hsStageInfo.pName = hsShader->GetEntryPoint().c_str(); 
            hsStageInfo.pSpecializationInfo = nullptr;

            // add hull shader stage to shader stages
            shaderStages.push_back(hsStageInfo);
        }

        auto dsShader = SafeCast<DomainShaderVulKan>(desc.pDomainShader);
        if (dsShader)
        {
            // check domain shader module
            VkShaderModule dsModule = dsShader->GetShaderModule();
            if (!dsModule)
            {
                ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: DomainShader module is null");
                return false;
            }
            VkPipelineShaderStageCreateInfo dsStageInfo{};
            dsStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            dsStageInfo.stage = VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;
            dsStageInfo.module = dsModule;
            dsStageInfo.pName = dsShader->GetEntryPoint().c_str(); 
            dsStageInfo.pSpecializationInfo = nullptr;

            // add depth stencil shader stage to shader stages
            shaderStages.push_back(dsStageInfo);
        }

        // Translate the input layout into VkVertexInputBindingDescription / VkVertexInputAttributeDescription.
        // The graphics pipeline itself is not created yet, but the layout is validated here so an
        // invalid declaration fails early instead of producing a mismatched vertex shader at draw time.
        VertexInputStateVulkan vertexInputState;
        if (!BuildVertexInputState(desc, vertexInputState))
        {
            ThrowErrorMessage("Error building vertex input state for VertexInputStateVulkan");
            return false;
        }

        // ---- Input assembly ----
        // pInputAssemblyState is mandatory for graphics pipelines. Topology is declared dynamic
        // through VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY_EXT and overridden per draw by
        // IASetPrimitiveTopology, but the value stored here must still be a legal topology.
        VkPipelineInputAssemblyStateCreateInfo InputAssemblyState = {};
        InputAssemblyState.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        InputAssemblyState.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        // Primitive restart is not covered by VK_EXT_extended_dynamic_state (making it dynamic
        // requires extended_dynamic_state2), so it stays baked into the pipeline.
        InputAssemblyState.primitiveRestartEnable = VK_FALSE;

        // ---- Dynamic states ----
        
        m_DynamicStates.clear();
        // Viewport and scissor are already set per frame by RSSetViewports/RSSetScissorRects.
        m_DynamicStates.push_back(VK_DYNAMIC_STATE_VIEWPORT);
        m_DynamicStates.push_back(VK_DYNAMIC_STATE_SCISSOR);
        // VK_EXT_extended_dynamic_state allows you to set the primitive topology for each draw call, which is necessary for IASetPrimitiveTopology.
        m_DynamicStates.push_back(VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY_EXT);

        m_DynamicState = {};
        m_DynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        m_DynamicState.dynamicStateCount = static_cast<uint32_t>(m_DynamicStates.size());
        m_DynamicState.pDynamicStates = m_DynamicStates.data();

        // ---- Dynamic rendering attachment formats ----
        // With VK_KHR_dynamic_rendering the pipeline describes its attachments here instead of a
        // VkRenderPass; when the pipeline is created, renderPass must stay VK_NULL_HANDLE.
        if (desc.NumRenderTargets > MAX_RENDER_TARGETS)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan: NumRenderTargets exceeds 8");
            return false;
        }

        VkFormat colorFormats[MAX_RENDER_TARGETS] = {};
        for (uint32_t i = 0; i < desc.NumRenderTargets; ++i)
        {
            const VkFormat format = ToVkFormat(desc.RenderTargetFormats[i]);
            if (format == VK_FORMAT_UNDEFINED)
            {
                ThrowErrorMessage("RHIPipelineStateVulkan: render target " + std::to_string(i)
                    + " uses a format with no Vulkan equivalent");
                return false;
            }
            colorFormats[i] = format;
        }

        // Unknown depth means "no depth attachment"; any other value must map to a real format.
        const VkFormat depthFormat = ToVkFormat(desc.DepthStencilFormat);
        if (depthFormat == VK_FORMAT_UNDEFINED && desc.DepthStencilFormat != RHITextureFormat::Unknown)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan: depth-stencil format has no Vulkan equivalent");
            return false;
        }

        // Combined depth-stencil formats must also be declared for the stencil aspect.
        const VkFormat stencilFormat =
            (depthFormat == VK_FORMAT_D24_UNORM_S8_UINT || depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT)
                ? depthFormat
                : VK_FORMAT_UNDEFINED;

        VkPipelineRenderingCreateInfo renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
        renderingInfo.colorAttachmentCount    = desc.NumRenderTargets;
        renderingInfo.pColorAttachmentFormats = desc.NumRenderTargets > 0 ? colorFormats : nullptr;
        renderingInfo.depthAttachmentFormat   = depthFormat;
        renderingInfo.stencilAttachmentFormat = stencilFormat;

        // ---- Viewport & scissor ----
        // Both are dynamic (see m_DynamicStates), so the arrays stay null, but the counts are still
        // declared and must match what vkCmdSetViewport/vkCmdSetScissor pass at draw time.
        // TODO: support multiple viewports through VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT_EXT /
        //       SCISSOR_WITH_COUNT_EXT, which also requires switching CommandListVK_Rasterizer to
        //       pfnCmdSetViewportWithCountEXT / pfnCmdSetScissorWithCountEXT.
        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.pViewports = nullptr;
        viewportState.scissorCount = 1;
        viewportState.pScissors = nullptr;

        // ---- Rasterization ----
        const RasterizerStateDesc& rasterizer = desc.RasterizerState;
        VkPipelineRasterizationStateCreateInfo rasterizationState{};
        rasterizationState.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        // D3D12 DepthClipEnable = TRUE maps to depthClampEnable = VK_FALSE (clipping, not clamping).
        rasterizationState.depthClampEnable = rasterizer.DepthClipEnable ? VK_FALSE : VK_TRUE;
        rasterizationState.rasterizerDiscardEnable = VK_FALSE;
        rasterizationState.polygonMode = (rasterizer.FillMode == RHIFillMode::Wireframe) ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
        switch (rasterizer.CullMode)
        {
        case RHICullMode::None:  rasterizationState.cullMode = VK_CULL_MODE_NONE;      break;
        case RHICullMode::Front: rasterizationState.cullMode = VK_CULL_MODE_FRONT_BIT; break;
        case RHICullMode::Back:
        default:                 rasterizationState.cullMode = VK_CULL_MODE_BACK_BIT;  break;
        }
        // RSSetViewports flips Y (origin + height, negative height), so clip space keeps D3D's
        // convention and a clockwise triangle is front facing, matching FrontCounterClockwise = FALSE.
        rasterizationState.frontFace = rasterizer.FrontCounterClockwise ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
        rasterizationState.depthBiasEnable = (rasterizer.DepthBias != 0 || rasterizer.SlopeScaledDepthBias != 0.0f) ? VK_TRUE : VK_FALSE;
        rasterizationState.depthBiasConstantFactor = static_cast<float>(rasterizer.DepthBias);
        rasterizationState.depthBiasClamp = rasterizer.DepthBiasClamp;
        rasterizationState.depthBiasSlopeFactor = rasterizer.SlopeScaledDepthBias;
        // D3D12 has no LineWidth and is fixed at 1.0, so keep both backends identical. Wide lines
        // would additionally require the wideLines feature, which is not requested.
        rasterizationState.lineWidth = 1.0f;

        // ---- Multisample ----
        // TODO: read the sample count once GraphicsPipelineStateDesc carries one (D3D12 SampleDesc.Count = 1).
        VkPipelineMultisampleStateCreateInfo multisampleState{};
        multisampleState.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampleState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        multisampleState.sampleShadingEnable = VK_FALSE;
        multisampleState.minSampleShading = 0.0f;
        multisampleState.pSampleMask = nullptr;                  // null means every sample is enabled
        multisampleState.alphaToCoverageEnable = desc.BlendState.AlphaToCoverageEnable ? VK_TRUE : VK_FALSE;
        multisampleState.alphaToOneEnable = VK_FALSE;

        // ---- Depth-stencil ----
        // ValidateDepthStencilState has already rejected any configuration that cannot be honoured,
        // so the description can be translated as-is.
        const DepthStencilStateDesc& depthStencil = desc.DepthStencilState;
        VkPipelineDepthStencilStateCreateInfo depthStencilState{};
        depthStencilState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencilState.depthTestEnable  = depthStencil.DepthEnable ? VK_TRUE : VK_FALSE;
        depthStencilState.depthWriteEnable = depthStencil.DepthWriteEnable ? VK_TRUE : VK_FALSE;
        depthStencilState.depthCompareOp   = ToVkCompareOp(depthStencil.DepthFunc);
        // D3D12 has no depth bounds test, so keep it disabled to stay behaviourally identical.
        depthStencilState.depthBoundsTestEnable = VK_FALSE;
        depthStencilState.stencilTestEnable = depthStencil.StencilEnable ? VK_TRUE : VK_FALSE;
        depthStencilState.front = ToVkStencilOpState(depthStencil.FrontFace,
            depthStencil.StencilReadMask, depthStencil.StencilWriteMask);
        depthStencilState.back = ToVkStencilOpState(depthStencil.BackFace,
            depthStencil.StencilReadMask, depthStencil.StencilWriteMask);
        depthStencilState.minDepthBounds = 0.0f;
        depthStencilState.maxDepthBounds = 1.0f;

        // ---- Color blend ----
        // attachmentCount has to equal NumRenderTargets, the same value that drives renderingInfo.
        // Without independent blend every target reuses slot 0, which is what D3D12 does with
        // IndependentBlendEnable = FALSE.
        std::vector<VkPipelineColorBlendAttachmentState> colorBlendAttachments;
        colorBlendAttachments.reserve(desc.NumRenderTargets);
        for (uint32_t i = 0; i < desc.NumRenderTargets; ++i)
        {
            const uint32_t slot = desc.BlendState.IndependentBlendEnable ? i : 0;
            colorBlendAttachments.push_back(ToVkColorBlendAttachment(desc.BlendState.RenderTarget[slot]));
        }

        VkPipelineColorBlendStateCreateInfo colorBlendState{};
        colorBlendState.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlendState.logicOpEnable = VK_FALSE;                // RHI has no logic op yet
        colorBlendState.logicOp = VK_LOGIC_OP_NO_OP;
        colorBlendState.attachmentCount = static_cast<uint32_t>(colorBlendAttachments.size());
        colorBlendState.pAttachments = colorBlendAttachments.empty() ? nullptr : colorBlendAttachments.data();
        colorBlendState.blendConstants[0] = 0.0f;
        colorBlendState.blendConstants[1] = 0.0f;
        colorBlendState.blendConstants[2] = 0.0f;
        colorBlendState.blendConstants[3] = 0.0f;

        // ---- Graphics pipeline ----
        // TODO: hull/domain shaders additionally need VkPipelineTessellationStateCreateInfo
        //       (patchControlPoints); they are currently accepted by the stage list but not valid to create.
        VkGraphicsPipelineCreateInfo graphicsInfo{};
        graphicsInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        // Dynamic rendering: the attachment formats travel in pNext and renderPass must stay null.
        graphicsInfo.pNext = &renderingInfo;
        graphicsInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
        graphicsInfo.pStages = shaderStages.data();
        graphicsInfo.pVertexInputState = &vertexInputState.CreateInfo;
        graphicsInfo.pInputAssemblyState = &InputAssemblyState;
        graphicsInfo.pViewportState = &viewportState;
        graphicsInfo.pRasterizationState = &rasterizationState;
        graphicsInfo.pMultisampleState = &multisampleState;
        graphicsInfo.pDepthStencilState = &depthStencilState;
        graphicsInfo.pColorBlendState = &colorBlendState;
        graphicsInfo.pDynamicState = &m_DynamicState;
        graphicsInfo.pTessellationState = nullptr;
        graphicsInfo.layout = rootSig->GetPipelineLayout();
        graphicsInfo.renderPass = VK_NULL_HANDLE;
        graphicsInfo.subpass = 0;
        graphicsInfo.basePipelineHandle = VK_NULL_HANDLE;
        graphicsInfo.basePipelineIndex = -1;

        VkPipeline graphicsPipeline = VK_NULL_HANDLE;
        if (vkCreateGraphicsPipelines(
                *VKDevice,
                VK_NULL_HANDLE,   // no pipeline cache
                1,
                &graphicsInfo,
                nullptr,
                &graphicsPipeline) != VK_SUCCESS)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: Failed to create graphics pipeline");
            return false;
        }

        m_Pipeline = graphicsPipeline;
        Type = PipelineStateType::Graphics;
        m_Device = VKDevice;
        return true;
    }

    bool RHIPipelineStateVulkan::Initialize(Device* device, const ComputePipelineStateDesc& desc)
    {
        // check params
        if (!device || !desc.pRootSignature || !desc.pComputeShader)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: Device, RootSignature, or ComputeShader is null");
            return false;
        }

        // check vulkan device
        auto vulkanDevice = SafeCast<DeviceVulKan>(device);
        auto VKDevice = vulkanDevice->GetDevice();
        if (!VKDevice)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: Device is null");
            return false;
        }

        // check root signature
        auto rootSig = SafeCast<RHIRootSignatureVulKan>(desc.pRootSignature);
        if (!rootSig->IsValid())
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: RootSignature is not a RHIRootSignatureVulKan");
            return false;
        }

        // check compute shader
        auto computeShader = SafeCast<ComputeShaderVulKan>(desc.pComputeShader);
        if (!computeShader)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: ComputeShader is not a ComputeShaderVulKan");
            return false;
        }

        // check compute shader module
        VkShaderModule computeModule = computeShader->GetShaderModule();
        if (!computeModule)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: ComputeShader module is null");
            return false;
        }

        VkPipelineShaderStageCreateInfo computeStageInfo{};
        computeStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        computeStageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        computeStageInfo.module = computeModule;
        computeStageInfo.pName = computeShader->GetEntryPoint().c_str(); 
        computeStageInfo.pSpecializationInfo = nullptr;

        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 0;           // TODO: no descriptor sets
        layoutInfo.pushConstantRangeCount = 0;   // TODO: no push constants


        VkComputePipelineCreateInfo pipelineInfo{};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        pipelineInfo.stage = computeStageInfo;
        pipelineInfo.layout = rootSig->GetPipelineLayout();    // pipeline Layout
        pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
        pipelineInfo.basePipelineIndex = -1;

        VkPipeline computePipeline;
        if (vkCreateComputePipelines(
                *VKDevice, 
                VK_NULL_HANDLE,   // If it's nullptr, don't use the pipeline cache
                1,
                &pipelineInfo, 
                VK_NULL_HANDLE, 
                &computePipeline) != VK_SUCCESS) {
            // failed to create compute pipeline
            ThrowErrorMessage("RHIPipelineStateVulkan::Initialize: Failed to create compute pipeline");
            return false;
        }

        m_Pipeline = computePipeline;
        Type = PipelineStateType::Compute;
        m_Device = VKDevice;
        return true;
    }

    void RHIPipelineStateVulkan::Shutdown()
    {
        if (m_Pipeline != VK_NULL_HANDLE)
        {
            vkDestroyPipeline(*m_Device, m_Pipeline, nullptr);
            m_Pipeline = VK_NULL_HANDLE;
        }
        m_Device = nullptr;

        m_DynamicStates.clear();
        m_DynamicState = {};

        Type = PipelineStateType::Unknown;
    }

    bool RHIPipelineStateVulkan::IsValid() const
    {
        return m_Pipeline != VK_NULL_HANDLE && Type != PipelineStateType::Unknown;
    }

    PipelineStateType RHIPipelineStateVulkan::GetType() const
    {
        return Type;
    }

    // ============== DeviceVulKan ==============
    std::shared_ptr<RHIPipelineState> DeviceVulKan::CreateGraphicsPipelineState(const GraphicsPipelineStateDesc& desc)
    {
        auto pipelineState = std::make_shared<RHIPipelineStateVulkan>();
        if (pipelineState->Initialize(this, desc))
        {
            return pipelineState;
        }
        return nullptr;
    }

    std::shared_ptr<RHIPipelineState> DeviceVulKan::CreateComputePipelineState(const ComputePipelineStateDesc& desc)
    {
        auto pipelineState = std::make_shared<RHIPipelineStateVulkan>();
        if (pipelineState->Initialize(this, desc))
        {
            return pipelineState;
        }
        return nullptr;
    }

    void DeviceVulKan::DeletePipelineState(std::shared_ptr<RHIPipelineState>& pipelineState)
    {
        if (pipelineState)
        {
            auto vulkanPipelineState = SafeCast<RHIPipelineStateVulkan>(pipelineState.get());
            if (vulkanPipelineState)
            {
                vulkanPipelineState->Shutdown();
            }
            pipelineState.reset();
        }
    }

} // namespace RHI
