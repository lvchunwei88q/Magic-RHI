#include "Common/RHIConfig.h"
#include "RHICommandListD3D12.h"

namespace RHI
{
    void CommandListD3D12::BeginRendering(const RHIRenderingDesc& desc)
    {
        // D3D12 has no render-pass object: the scope is emulated by binding the views and
        // turning LoadOp::Clear into the corresponding clear commands. Everything else is
        // validated here rather than repaired, so a wrong description fails on both backends.
        ThrowIf(desc.NumColorAttachments > MAX_RENDER_TARGETS,
            "RHIRenderingDesc.NumColorAttachments exceeds MAX_RENDER_TARGETS");
        ThrowIf(desc.NumColorAttachments == 0 && desc.DepthStencil.pView == nullptr,
            "RHIRenderingDesc declares neither a color attachment nor a depth-stencil attachment");
        ThrowIf(m_InProgressRendering,
            "A rendering scope is already open; call EndRendering before BeginRendering");

        const RHIDepthStencilAttachmentDesc& depthDesc = desc.DepthStencil;
        if (depthDesc.pView == nullptr)
        {
            ThrowIf(depthDesc.DepthLoadOp != RHILoadOp::Load || depthDesc.DepthStoreOp != RHIStoreOp::Store ||
                    depthDesc.StencilLoadOp != RHILoadOp::Load || depthDesc.StencilStoreOp != RHIStoreOp::Store ||
                    depthDesc.HasStencil,
                "RHIRenderingDesc.DepthStencil has no view but still carries depth-stencil configuration");
        }
        else
        {
            ThrowIf(!depthDesc.HasStencil &&
                    (depthDesc.StencilLoadOp != RHILoadOp::Load || depthDesc.StencilStoreOp != RHIStoreOp::Store),
                "RHIRenderingDesc.DepthStencil carries stencil load/store operations but HasStencil is false");
        }

        std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> rtHandles(desc.NumColorAttachments);
        uint32_t renderWidth = 0;
        uint32_t renderHeight = 0;

        for (uint32_t i = 0; i < desc.NumColorAttachments; ++i)
        {
            ThrowIf(desc.ColorAttachments[i].pView == nullptr,
                "RHIRenderingDesc.ColorAttachments contains a null view");

            auto* renderTarget = SafeCast<RenderTargetViewD3D12>(desc.ColorAttachments[i].pView);
            ThrowIf(renderTarget == nullptr, "Render target view is not a D3D12 render target view");

            // Same rule as the Vulkan backend: a back buffer's contents are undefined after acquire,
            // so Load would carry the previous frame on D3D12 and lose it on Vulkan.
            ThrowIf(desc.ColorAttachments[i].LoadOp == RHILoadOp::Load && renderTarget->IsSwapChainBackBuffer(),
                "RHIRenderingDesc.ColorAttachments[" + std::to_string(i) + "].LoadOp is Load on a swap chain "
                "back buffer: its contents are undefined after acquire, so the previous frame cannot be "
                "preserved; use RHILoadOp::Clear or RHILoadOp::DontCare");

            const uint32_t width = renderTarget->GetWidth();
            const uint32_t height = renderTarget->GetHeight();
            ThrowIf(width == 0 || height == 0, "Render target view reports an empty extent");

            if (i == 0)
            {
                renderWidth = width;
                renderHeight = height;
            }
            else
            {
                ThrowIf(renderWidth != width || renderHeight != height,
                    "All D3D12 render targets must have the same dimensions");
            }

            rtHandles[i] = *renderTarget->GetCPUDescriptorHandle();
        }

        const D3D12_CPU_DESCRIPTOR_HANDLE* pDSVHandle = nullptr;
        if (depthDesc.pView != nullptr)
        {
            auto* depthStencilView = SafeCast<DepthStencilViewD3D12>(depthDesc.pView);
            ThrowIf(depthStencilView == nullptr, "Depth stencil view is not a D3D12 depth stencil view");

            if (renderWidth == 0 || renderHeight == 0)
            {
                renderWidth = depthStencilView->GetWidth();
                renderHeight = depthStencilView->GetHeight();
            }
            else
            {
                ThrowIf(renderWidth != depthStencilView->GetWidth() ||
                        renderHeight != depthStencilView->GetHeight(),
                    "Depth stencil dimensions must match the render targets");
            }

            pDSVHandle = depthStencilView->GetCPUDescriptorHandle();
        }

        ThrowIf(renderWidth == 0 || renderHeight == 0, "Rendering attachments have an empty extent");

        // Same rule as Vulkan: a render area that does not fit is an error, never clamped.
        if (desc.RenderArea.Width != 0 && desc.RenderArea.Height != 0)
        {
            ThrowIf(desc.RenderArea.X > renderWidth || desc.RenderArea.Y > renderHeight ||
                    desc.RenderArea.Width > renderWidth - desc.RenderArea.X ||
                    desc.RenderArea.Height > renderHeight - desc.RenderArea.Y,
                "RHIRenderingDesc.RenderArea exceeds the attachment extent");
        }

        // Binding the views is the whole "scope" on D3D12: there is no render-pass object, so
        // everything the scope promises beyond this is expressed as clear commands below.
        m_pCommandList->OMSetRenderTargets(desc.NumColorAttachments,
            rtHandles.empty() ? nullptr : rtHandles.data(), FALSE, pDSVHandle);

        // A zero-sized RenderArea means "the whole attachment", so the default is resolved here,
        // once. Every consumer of the scope — the LoadOp::Clear emissions below and both Clear*
        // entries — then works from the same concrete rect.
        m_CurrentRenderArea.left = 0;
        m_CurrentRenderArea.top = 0;
        m_CurrentRenderArea.right = static_cast<LONG>(renderWidth);
        m_CurrentRenderArea.bottom = static_cast<LONG>(renderHeight);
        if (desc.RenderArea.Width != 0 && desc.RenderArea.Height != 0)
        {
            m_CurrentRenderArea.left = static_cast<LONG>(desc.RenderArea.X);
            m_CurrentRenderArea.top = static_cast<LONG>(desc.RenderArea.Y);
            m_CurrentRenderArea.right = static_cast<LONG>(desc.RenderArea.X + desc.RenderArea.Width);
            m_CurrentRenderArea.bottom = static_cast<LONG>(desc.RenderArea.Y + desc.RenderArea.Height);
        }

        // A full-area clear is expressed as "no rects" so the driver/debug layer recognizes the
        // whole subresource as initialized, which placed render targets and depth targets require.
        const bool bFullRenderArea = m_CurrentRenderArea.left == 0 && m_CurrentRenderArea.top == 0 &&
            m_CurrentRenderArea.right == static_cast<LONG>(renderWidth) &&
            m_CurrentRenderArea.bottom == static_cast<LONG>(renderHeight);
        const UINT clearRectCount = bFullRenderArea ? 0u : 1u;
        const D3D12_RECT* pClearRects = bFullRenderArea ? nullptr : &m_CurrentRenderArea;

        // Load and DontCare emit nothing: D3D12 cannot discard, and keeping the previous
        // contents is the conservative equivalent of "undefined".
        for (uint32_t i = 0; i < desc.NumColorAttachments; ++i)
        {
            const RHIRenderAttachmentDesc& attachment = desc.ColorAttachments[i];
            if (attachment.LoadOp != RHILoadOp::Clear)
                continue;

            auto* renderTarget = SafeCast<RenderTargetViewD3D12>(attachment.pView);
            ThrowIf(renderTarget == nullptr, "Render target view is not a D3D12 render target view");

            m_pCommandList->ClearRenderTargetView(*renderTarget->GetCPUDescriptorHandle(),
                attachment.ClearColor, clearRectCount, pClearRects);
        }

        if (depthDesc.pView != nullptr)
        {
            D3D12_CLEAR_FLAGS clearFlags = static_cast<D3D12_CLEAR_FLAGS>(0);
            if (depthDesc.DepthLoadOp == RHILoadOp::Clear)
                clearFlags |= D3D12_CLEAR_FLAG_DEPTH;
            if (depthDesc.HasStencil && depthDesc.StencilLoadOp == RHILoadOp::Clear)
                clearFlags |= D3D12_CLEAR_FLAG_STENCIL;

            if (clearFlags != 0)
            {
                auto* depthStencilView = SafeCast<DepthStencilViewD3D12>(depthDesc.pView);
                ThrowIf(depthStencilView == nullptr, "Depth stencil view is not a D3D12 depth stencil view");

                m_pCommandList->ClearDepthStencilView(*depthStencilView->GetCPUDescriptorHandle(),
                    clearFlags, depthDesc.ClearDepth, depthDesc.ClearStencil,
                    clearRectCount, pClearRects);
            }
        }

        // Cache the scope for the Clear* entries: which views are bound, whether the depth
        // attachment carries a stencil aspect, and the render area to clear. Mirrors what the
        // Vulkan backend keeps from its VkRenderingInfo.
        m_CurrentRenderTargets.clear();
        m_CurrentRenderTargets.reserve(desc.NumColorAttachments);
        for (uint32_t i = 0; i < desc.NumColorAttachments; ++i)
            m_CurrentRenderTargets.push_back(SafeCast<RenderTargetViewD3D12>(desc.ColorAttachments[i].pView));

        m_CurrentDepthTarget = depthDesc.pView != nullptr
            ? SafeCast<DepthStencilViewD3D12>(depthDesc.pView) : nullptr;
        m_CurrentDepthHasStencil = depthDesc.pView != nullptr && depthDesc.HasStencil;

        m_InProgressRendering = true;
    }

    void CommandListD3D12::EndRendering()
    {
        ThrowIf(!m_InProgressRendering,
            "EndRendering was called but no rendering scope is open");

        // Drop the attachment cache together with the scope: a stale entry would let a clear
        // target a view that the next scope never bound.
        m_CurrentRenderTargets.clear();
        m_CurrentDepthTarget = nullptr;
        m_CurrentDepthHasStencil = false;
        m_CurrentRenderArea = {};
        m_InProgressRendering = false;
    }
}
