#include "RHICommandListVulKan.h"

namespace RHI
{
    void CommandListVulKan::ValidateBoundPipelineState(const RHIPipelineState* pPipelineState) const
    {
        if (!pPipelineState)
            return;

        RHITextureFormat colorFormats[MAX_RENDER_TARGETS] = {};
        const uint32_t colorCount = static_cast<uint32_t>(
            m_CurrentRenderTargets.size() < MAX_RENDER_TARGETS ? m_CurrentRenderTargets.size() : MAX_RENDER_TARGETS);
        for (uint32_t i = 0; i < colorCount; ++i)
            colorFormats[i] = m_CurrentRenderTargets[i]->GetFormat();

        const RHITextureFormat depthFormat = m_CurrentDepthTarget
            ? m_CurrentDepthTarget->GetFormat()
            : RHITextureFormat::Unknown;
        ValidateBoundPipelineAttachments(*pPipelineState, colorCount, colorFormats, depthFormat);
    }

    void CommandListVulKan::SetPipelineState(RHIPipelineState* pPipelineState,PipelineStateType stateType)
    {
        if (!pPipelineState)
        {
#if RHI_ENABLE_DEBUG_INFO
            ThrowErrorMessage("This PSO is empty");
#endif
            return;
        }

        if(stateType != pPipelineState->GetType()){
#if RHI_ENABLE_DEBUG_INFO
            ThrowErrorMessage("This PSO is not as expected");
#endif
            return;
        }
        
        RHIPipelineStateVulkan* pso = SafeCast<RHIPipelineStateVulkan>(pPipelineState);
        if (!pso || !pso->IsValid())
        {
            ThrowErrorMessage("SetPipelineState: PSO is not a valid RHIPipelineStateVulkan");
            return;
        }

        if (stateType == PipelineStateType::Graphics)
        {
            if (!m_InProgressRendering)
                ThrowErrorMessage("SetPipelineState: Graphics PSO must be bound inside an open rendering scope; call BeginRendering first");
            ValidateBoundPipelineState(pPipelineState);
            vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pso->GetPipeline());
        }
        else if (stateType == PipelineStateType::Compute)
        {
            vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pso->GetPipeline());
        }
    }
}
