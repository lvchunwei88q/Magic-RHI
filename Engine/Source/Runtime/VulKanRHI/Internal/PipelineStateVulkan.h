#pragma once

#include <RHIPipelineState.h>
#include <vulkan/vulkan.h>

#include <vector>

namespace RHI
{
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

        // Declared dynamic states (viewport/scissor, plus primitive topology when available)
        const VkPipelineDynamicStateCreateInfo* GetDynamicState() const { return &m_DynamicState; }

    private:
        PipelineStateType Type = PipelineStateType::Unknown;
        VkPipeline m_Pipeline = VK_NULL_HANDLE;
        const VkDevice* m_Device = nullptr;

        // The dynamic parameters currently used in PSO
        std::vector<VkDynamicState> m_DynamicStates;
        VkPipelineDynamicStateCreateInfo m_DynamicState{};
    };

} // namespace RHI
