#include "RHICommandListD3D12.h"
#include "RHIPipelineStateD3D12.h"

namespace RHI
{
    void CommandListD3D12::ValidateBoundPipelineState(const RHIPipelineState* pPipelineState) const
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

    void CommandListD3D12::SetPipelineState(RHIPipelineState* pPipelineState,PipelineStateType stateType)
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
            

        auto pso = static_cast<RHIPipelineStateD3D12*>(pPipelineState);
        if (!pso->IsValid())
        {
#if RHI_ENABLE_DEBUG_INFO
            ThrowErrorMessage("This PSO cannot be converted");
#endif
            return;           
        }

        if (stateType == PipelineStateType::Graphics)
        {
            if (!m_InProgressRendering)
                ThrowErrorMessage("SetPipelineState: Graphics PSO must be bound inside an open rendering scope; call BeginRendering first");
            ValidateBoundPipelineState(pPipelineState);
            m_pCommandList->SetPipelineState(pso->GetPipelineState());
        }
        else if(stateType == PipelineStateType::Compute){
            m_pCommandList->SetPipelineState(pso->GetPipelineState());
        }
    }
}
