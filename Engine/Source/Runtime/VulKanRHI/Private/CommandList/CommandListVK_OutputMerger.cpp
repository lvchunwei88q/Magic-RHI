#include "CoreMinimal.h"
#include "RHICommandListVulKan.h"

namespace RHI
{
    namespace
    {
        VkAttachmentLoadOp ToVkLoadOp(RHILoadOp LoadOp)
        {
            switch (LoadOp)
            {
            case RHILoadOp::Load:     return VK_ATTACHMENT_LOAD_OP_LOAD;
            case RHILoadOp::Clear:    return VK_ATTACHMENT_LOAD_OP_CLEAR;
            case RHILoadOp::DontCare: return VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            }
            // Unknown value: keep the previous contents rather than clearing behind the caller's back.
            return VK_ATTACHMENT_LOAD_OP_LOAD;
        }

        VkAttachmentStoreOp ToVkStoreOp(RHIStoreOp StoreOp)
        {
            switch (StoreOp)
            {
            case RHIStoreOp::Store:    return VK_ATTACHMENT_STORE_OP_STORE;
            case RHIStoreOp::DontCare: return VK_ATTACHMENT_STORE_OP_DONT_CARE;
            }
            return VK_ATTACHMENT_STORE_OP_STORE;
        }
    }

    void CommandListVulKan::BeginRendering(const RHIRenderingDesc& desc)
    {
        // Validate instead of repairing: a contradictory description is a caller bug, and
        // silently fixing it here would hide the same bug on the other backend.
        ThrowIf(desc.NumColorAttachments > MAX_RENDER_TARGETS,
            "RHIRenderingDesc.NumColorAttachments exceeds MAX_RENDER_TARGETS");
        ThrowIf(desc.NumColorAttachments == 0 && desc.DepthStencil.pView == nullptr,
            "RHIRenderingDesc declares neither a color attachment nor a depth-stencil attachment");
        ThrowIf(m_InProgressRendering,
            "A rendering scope is already open; call EndRendering before BeginRendering");

        std::vector<VkRenderingAttachmentInfoKHR> colorAttachments(desc.NumColorAttachments);
        uint32_t renderWidth = 0;
        uint32_t renderHeight = 0;

        for (uint32_t i = 0; i < desc.NumColorAttachments; ++i)
        {
            const RHIRenderAttachmentDesc& attachmentDesc = desc.ColorAttachments[i];
            ThrowIf(attachmentDesc.pView == nullptr,
                "RHIRenderingDesc.ColorAttachments contains a null view");

            auto* renderTarget = SafeCast<RenderTargetViewVulKan>(attachmentDesc.pView);
            ThrowIf(renderTarget == nullptr, "Render target view is not a Vulkan render target view");
            ThrowIf(renderTarget->GetImageView() == VK_NULL_HANDLE, "Render target image view is null");

            // A back buffer's contents are undefined once acquired - the transition there starts from
            // UNDEFINED on purpose - so Load cannot mean "keep what the previous frame left". D3D12
            // would keep them, which is exactly the divergence this rejects.
            ThrowIf(attachmentDesc.LoadOp == RHILoadOp::Load && renderTarget->IsSwapChainBackBuffer(),
                "RHIRenderingDesc.ColorAttachments[" + std::to_string(i) + "].LoadOp is Load on a swap chain "
                "back buffer: its contents are undefined after acquire, so the previous frame cannot be "
                "preserved; use RHILoadOp::Clear or RHILoadOp::DontCare");

            if (i == 0)
            {
                renderWidth = renderTarget->GetWidth();
                renderHeight = renderTarget->GetHeight();
            }
            else
            {
                ThrowIf(renderWidth != renderTarget->GetWidth() || renderHeight != renderTarget->GetHeight(),
                    "All Vulkan render targets must have the same dimensions");
            }

            VkRenderingAttachmentInfoKHR& attachment = colorAttachments[i];
            attachment = {};
            attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR;
            attachment.imageView = renderTarget->GetImageView();
            attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            attachment.loadOp = ToVkLoadOp(attachmentDesc.LoadOp);
            attachment.storeOp = ToVkStoreOp(attachmentDesc.StoreOp);
            attachment.clearValue.color.float32[0] = attachmentDesc.ClearColor[0];
            attachment.clearValue.color.float32[1] = attachmentDesc.ClearColor[1];
            attachment.clearValue.color.float32[2] = attachmentDesc.ClearColor[2];
            attachment.clearValue.color.float32[3] = attachmentDesc.ClearColor[3];
        }

        VkRenderingAttachmentInfoKHR depthAttachment{};
        VkRenderingAttachmentInfoKHR stencilAttachment{};
        const RHIDepthStencilAttachmentDesc& depthDesc = desc.DepthStencil;
        bool bHasStencilAttachment = false;

        if (depthDesc.pView != nullptr)
        {
            auto* depthStencilView = SafeCast<DepthStencilViewVulKan>(depthDesc.pView);
            ThrowIf(depthStencilView == nullptr, "Depth stencil view is not a Vulkan depth stencil view");
            ThrowIf(depthStencilView->GetImageView() == VK_NULL_HANDLE, "Depth stencil image view is null");

            if (renderWidth == 0 || renderHeight == 0)
            {
                renderWidth = depthStencilView->GetWidth();
                renderHeight = depthStencilView->GetHeight();
            }
            else
            {
                ThrowIf(renderWidth != depthStencilView->GetWidth() || renderHeight != depthStencilView->GetHeight(),
                    "Depth stencil dimensions must match the render targets");
            }

            depthAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR;
            depthAttachment.imageView = depthStencilView->GetImageView();
            depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depthAttachment.loadOp = ToVkLoadOp(depthDesc.DepthLoadOp);
            depthAttachment.storeOp = ToVkStoreOp(depthDesc.DepthStoreOp);
            depthAttachment.clearValue.depthStencil.depth = depthDesc.ClearDepth;
            depthAttachment.clearValue.depthStencil.stencil = depthDesc.ClearStencil;

            // The stencil attachment is handed over only when the caller declared a stencil
            // aspect. Supplying it for a depth-only format is a validation error, and NOT
            // supplying it while asking for stencil-specific ops would silently drop them.
            if (depthDesc.HasStencil)
            {
                stencilAttachment = depthAttachment;
                stencilAttachment.loadOp = ToVkLoadOp(depthDesc.StencilLoadOp);
                stencilAttachment.storeOp = ToVkStoreOp(depthDesc.StencilStoreOp);
                bHasStencilAttachment = true;
            }
            else
            {
                ThrowIf(depthDesc.StencilLoadOp != RHILoadOp::Load || depthDesc.StencilStoreOp != RHIStoreOp::Store,
                    "RHIRenderingDesc.DepthStencil carries stencil load/store operations but HasStencil is false");
            }
        }
        else
        {
            ThrowIf(depthDesc.DepthLoadOp != RHILoadOp::Load || depthDesc.DepthStoreOp != RHIStoreOp::Store ||
                    depthDesc.StencilLoadOp != RHILoadOp::Load || depthDesc.StencilStoreOp != RHIStoreOp::Store ||
                    depthDesc.HasStencil,
                "RHIRenderingDesc.DepthStencil has no view but still carries depth-stencil configuration");
        }

        ThrowIf(renderWidth == 0 || renderHeight == 0, "Dynamic rendering attachments have an empty extent");

        VkRect2D renderArea{};
        if (desc.RenderArea.Width == 0 || desc.RenderArea.Height == 0)
        {
            renderArea.offset = { 0, 0 };
            renderArea.extent = { renderWidth, renderHeight };
        }
        else
        {
            ThrowIf(desc.RenderArea.X > renderWidth || desc.RenderArea.Y > renderHeight ||
                    desc.RenderArea.Width > renderWidth - desc.RenderArea.X ||
                    desc.RenderArea.Height > renderHeight - desc.RenderArea.Y,
                "RHIRenderingDesc.RenderArea exceeds the attachment extent");
            renderArea.offset = { static_cast<int32_t>(desc.RenderArea.X), static_cast<int32_t>(desc.RenderArea.Y) };
            renderArea.extent = { desc.RenderArea.Width, desc.RenderArea.Height };
        }

        VkRenderingInfoKHR renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR;
        renderingInfo.renderArea = renderArea;
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = static_cast<uint32_t>(colorAttachments.size());
        renderingInfo.pColorAttachments = colorAttachments.empty() ? nullptr : colorAttachments.data();
        if (depthDesc.pView != nullptr)
        {
            renderingInfo.pDepthAttachment = &depthAttachment;
            if (bHasStencilAttachment)
                renderingInfo.pStencilAttachment = &stencilAttachment;
        }

        // Cache the bound attachments and area: ClearRenderTargetView needs them to translate a
        // view pointer into an attachment index, and vkCmdClearAttachments needs the rect.
        m_CurrentRenderTargets.clear();
        m_CurrentRenderTargets.reserve(desc.NumColorAttachments);
        for (uint32_t i = 0; i < desc.NumColorAttachments; ++i)
            m_CurrentRenderTargets.push_back(SafeCast<RenderTargetViewVulKan>(desc.ColorAttachments[i].pView));
        m_CurrentRenderArea = renderArea;

        m_CurrentDepthTarget = depthDesc.pView != nullptr
            ? SafeCast<DepthStencilViewVulKan>(depthDesc.pView) : nullptr;
        m_CurrentDepthHasStencil = depthDesc.pView != nullptr && depthDesc.HasStencil;

        ThrowIf(m_pfnCmdBeginRenderingKHR == nullptr, "vkCmdBeginRenderingKHR was not loaded");
        m_pfnCmdBeginRenderingKHR(m_CommandBuffer, &renderingInfo);
        m_InProgressRendering = true;
    }

    void CommandListVulKan::EndRendering()
    {
        ThrowIf(!m_InProgressRendering,
            "EndRendering was called but no rendering scope is open");
        ThrowIf(m_pfnCmdEndRenderingKHR == nullptr, "vkCmdEndRenderingKHR was not loaded");
        m_pfnCmdEndRenderingKHR(m_CommandBuffer);

        // Drop the attachment cache together with the scope. Leaving it behind made
        // ClearRenderTargetView resolve attachment indices against a previous scope.
        m_CurrentRenderTargets.clear();
        m_CurrentRenderArea = {};
        m_CurrentDepthTarget = nullptr;
        m_CurrentDepthHasStencil = false;
        m_InProgressRendering = false;
    }
}