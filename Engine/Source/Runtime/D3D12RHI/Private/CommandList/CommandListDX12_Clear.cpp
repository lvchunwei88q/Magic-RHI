#include "RHICommandListD3D12.h"

#include <algorithm>

namespace RHI
{
    namespace
    {
        // Both backends share one clear contract: the target must be an attachment of the scope
        // that is open right now, and the clear covers that scope's render area. D3D12 could clear
        // any DSV/RTV at any time, but it deliberately refuses what Vulkan cannot honour.
        const char* const kClearOutsideScope =
            "Clear calls require an open rendering scope; call them between BeginRendering and EndRendering";

        const char* const kClearTargetNotBound =
            "The view being cleared is not bound to the current rendering scope; the scope declares its "
            "attachments in RHIRenderingDesc, and a clear may only target one of them";

        const char* const kStencilWithoutAspect =
            "RHIClearFlags requests a stencil clear but the scope's depth-stencil attachment has no stencil "
            "aspect (RHIRenderingDesc.DepthStencil.HasStencil is false)";

        const char* const kCombinedSingleAspect =
            "A combined depth-stencil attachment can only be cleared as DepthStencil: Vulkan clears both "
            "aspects in one attachment clear, so a single-aspect clear cannot be honoured on both backends";
    }

    void CommandListD3D12::ClearRenderTargetView(RHIRenderTargetView* pView, const float* colorRGBA)
    {
        ThrowIf(pView == nullptr, "Render target view is null");
        ThrowIf(colorRGBA == nullptr, "Clear color is null");
        ThrowIf(!m_InProgressRendering, kClearOutsideScope);

        RenderTargetViewD3D12* pRTView = SafeCast<RenderTargetViewD3D12>(pView);
        ThrowIf(pRTView == nullptr, "Render target view is not a D3D12 render target view");

        const bool bBound = std::find(m_CurrentRenderTargets.begin(), m_CurrentRenderTargets.end(), pRTView)
            != m_CurrentRenderTargets.end();
        ThrowIf(!bBound, kClearTargetNotBound);

        const D3D12_RECT* pClearRect = m_bCurrentRenderAreaExplicit ? &m_CurrentRenderArea : nullptr;
        m_pCommandList->ClearRenderTargetView(*pRTView->GetCPUDescriptorHandle(), colorRGBA,
            pClearRect != nullptr ? 1u : 0u, pClearRect);
    }

    void CommandListD3D12::ClearDepthStencilView(RHIDepthStencilView* pView, RHIClearFlags clearFlags, float depth, uint8_t stencil)
    {
        ThrowIf(pView == nullptr, "Depth stencil view is null");
        ThrowIf(!m_InProgressRendering, kClearOutsideScope);
        ThrowIf(clearFlags == RHIClearFlags::None, "RHIClearFlags requests neither depth nor stencil");

        DepthStencilViewD3D12* pDSView = SafeCast<DepthStencilViewD3D12>(pView);
        ThrowIf(pDSView == nullptr, "Depth stencil view is not a D3D12 depth stencil view");
        ThrowIf(pDSView != m_CurrentDepthTarget, kClearTargetNotBound);

        const bool bDepth = EnumHasAnyFlags(clearFlags, RHIClearFlags::Depth);
        const bool bStencil = EnumHasAnyFlags(clearFlags, RHIClearFlags::Stencil);

        ThrowIf(bStencil && !m_CurrentDepthHasStencil, kStencilWithoutAspect);
        // Depth-only formats have nothing to clear on the stencil side, so Depth alone is the only
        // legal request there; combined formats only accept the pair.
        ThrowIf(m_CurrentDepthHasStencil && !(bDepth && bStencil), kCombinedSingleAspect);

        D3D12_CLEAR_FLAGS d3dClearFlags = static_cast<D3D12_CLEAR_FLAGS>(0);
        if (bDepth)
            d3dClearFlags |= D3D12_CLEAR_FLAG_DEPTH;
        if (bStencil)
            d3dClearFlags |= D3D12_CLEAR_FLAG_STENCIL;

        const D3D12_RECT* pClearRect = m_bCurrentRenderAreaExplicit ? &m_CurrentRenderArea : nullptr;
        m_pCommandList->ClearDepthStencilView(*pDSView->GetCPUDescriptorHandle(), d3dClearFlags,
            depth, stencil, pClearRect != nullptr ? 1u : 0u, pClearRect);
    }
}