#pragma once

#include <RHIPipelineState.h>
#include <vulkan/vulkan.h>

#include <vector>

namespace RHI
{
    /**
     * @brief Translated vertex input state.
     *
     * Owns the binding/attribute arrays, because VkPipelineVertexInputStateCreateInfo only
     * stores pointers into them. Keep this object alive until vkCreateGraphicsPipelines has
     * returned, and never copy it (the CreateInfo would keep pointing at the old arrays).
     */
    struct VertexInputState
    {
        std::vector<VkVertexInputBindingDescription>   Bindings;
        std::vector<VkVertexInputAttributeDescription> Attributes;
        VkPipelineVertexInputStateCreateInfo           CreateInfo{};

        VertexInputState() = default;
        VertexInputState(const VertexInputState&) = delete;
        VertexInputState& operator=(const VertexInputState&) = delete;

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

    class RHIPipelineStateVulkan : public RHIPipelineState
    {
    public:
        RHIPipelineStateVulkan();
        ~RHIPipelineStateVulkan();

        bool Initialize(Device* device, const GraphicsPipelineStateDesc& desc) override;
        bool Initialize(Device* device, const ComputePipelineStateDesc& desc) override;
        void Shutdown() override;

        bool IsValid() const override;
        PipelineStateType GetType() const override;

        // Get the underlying Vulkan pipeline handle
        VkPipeline GetPipeline() const { return m_Pipeline; }

        // Vertex input layout translated from GraphicsPipelineStateDesc::pInputElementDesc
        const VkPipelineVertexInputStateCreateInfo* GetVertexInputState() const { return &m_VertexInputState.CreateInfo; }

    private:
        PipelineStateType Type = PipelineStateType::Unknown;
        VkPipeline m_Pipeline = VK_NULL_HANDLE;
        const VkDevice* m_Device = nullptr;

        VertexInputState m_VertexInputState;
    };

} // namespace RHI
