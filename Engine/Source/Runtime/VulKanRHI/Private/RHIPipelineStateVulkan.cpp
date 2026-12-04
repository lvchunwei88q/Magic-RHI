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
        VkPipelineInputAssemblyStateCreateInfo m_InputAssemblyState = {};
        m_InputAssemblyState.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        m_InputAssemblyState.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        // Primitive restart is not covered by VK_EXT_extended_dynamic_state (making it dynamic
        // requires extended_dynamic_state2), so it stays baked into the pipeline.
        m_InputAssemblyState.primitiveRestartEnable = VK_FALSE;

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
        if (desc.NumRenderTargets > DRAW_MAX_RENDER_TARGETS)
        {
            ThrowErrorMessage("RHIPipelineStateVulkan: NumRenderTargets exceeds 8");
            return false;
        }

        VkFormat colorFormats[DRAW_MAX_RENDER_TARGETS] = {};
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

        Type = PipelineStateType::Graphics;
        m_Device = VKDevice;
        return false;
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
