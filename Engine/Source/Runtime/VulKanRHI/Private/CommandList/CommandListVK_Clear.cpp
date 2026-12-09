#include "RHICommandListVulKan.h"

namespace RHI
{
    void CommandListVulKan::ClearRenderTargetView(RHIRenderTargetView* pView, const float* colorRGBA)
    {
        ThrowIf(pView == nullptr, "Render target view is null");
        ThrowIf(colorRGBA == nullptr, "Clear color is null");
        ThrowIf(!m_InProgressRendering,
            "ClearRenderTargetView requires an open rendering scope; call it between BeginRendering and EndRendering");

        auto* renderTarget = SafeCast<RenderTargetViewVulKan>(pView);
        ThrowIf(renderTarget == nullptr, "Render target view is not a Vulkan render target view");

        // Find the index of the render target in the current dynamic rendering scope
        uint32_t attachmentIndex = 0;
        while (attachmentIndex < m_CurrentRenderTargets.size() && m_CurrentRenderTargets[attachmentIndex] != renderTarget)  ++attachmentIndex;
        // If the render target is not found, throw an error
        ThrowIf(attachmentIndex == m_CurrentRenderTargets.size(),
            "Render target view is not bound to the current dynamic rendering scope");

        VkClearAttachment attachment{};
        attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        attachment.colorAttachment = attachmentIndex;
        attachment.clearValue.color.float32[0] = colorRGBA[0];
        attachment.clearValue.color.float32[1] = colorRGBA[1];
        attachment.clearValue.color.float32[2] = colorRGBA[2];
        attachment.clearValue.color.float32[3] = colorRGBA[3];

        VkClearRect clearRect{};
        clearRect.rect = m_CurrentRenderArea;
        clearRect.baseArrayLayer = 0;
        clearRect.layerCount = 1;
        vkCmdClearAttachments(m_CommandBuffer, 1, &attachment, 1, &clearRect);
    }

    void CommandListVulKan::ClearDepthStencilView(RHIDepthStencilView* pView, RHIClearFlags clearFlags, float depth, uint8_t stencil)
    {
        ThrowIf(pView == nullptr, "Depth stencil view is null");
        // Vulkan has no depth-stencil clear outside a rendering instance: the attachment is only
        // reachable through vkCmdClearAttachments, which is recorded inside the scope.
        ThrowIf(!m_InProgressRendering,
            "ClearDepthStencilView requires an open rendering scope; Vulkan has no depth-stencil clear outside one");
        ThrowIf(clearFlags == RHIClearFlags::None, "RHIClearFlags requests neither depth nor stencil");

        auto* depthStencilView = SafeCast<DepthStencilViewVulKan>(pView);
        ThrowIf(depthStencilView == nullptr, "Depth stencil view is not a Vulkan depth stencil view");
        ThrowIf(depthStencilView != m_CurrentDepthTarget,
            "Depth stencil view is not bound to the current dynamic rendering scope");

        const bool bDepth = EnumHasAnyFlags(clearFlags, RHIClearFlags::Depth);
        const bool bStencil = EnumHasAnyFlags(clearFlags, RHIClearFlags::Stencil);

        ThrowIf(bStencil && !m_CurrentDepthHasStencil,
            "RHIClearFlags requests a stencil clear but the scope's depth-stencil attachment has no stencil "
            "aspect (RHIRenderingDesc.DepthStencil.HasStencil is false)");
        // A combined depth-stencil attachment is cleared as a whole: one clear value carries both
        // aspects, so there is no way to touch only one of them. D3D12 enforces the same rule so the
        // public contract stays identical on both backends.
        ThrowIf(m_CurrentDepthHasStencil && !(bDepth && bStencil),
            "A combined depth-stencil attachment can only be cleared as DepthStencil: Vulkan clears both "
            "aspects in one attachment clear, so a single-aspect clear cannot be honoured on both backends");

        VkClearAttachment attachment{};
        attachment.aspectMask = static_cast<VkImageAspectFlags>(
            VK_IMAGE_ASPECT_DEPTH_BIT | (bStencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0u));
        // The depth-stencil attachment is not indexed: colorAttachment must be 0 for it.
        attachment.colorAttachment = 0;
        attachment.clearValue.depthStencil.depth = depth;
        attachment.clearValue.depthStencil.stencil = stencil;

        VkClearRect clearRect{};
        clearRect.rect = m_CurrentRenderArea;
        clearRect.baseArrayLayer = 0;
        clearRect.layerCount = 1;
        vkCmdClearAttachments(m_CommandBuffer, 1, &attachment, 1, &clearRect);
    }
}