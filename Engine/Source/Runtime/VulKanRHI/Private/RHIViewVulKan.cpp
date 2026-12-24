#include "RHIVulKan.h"

namespace RHI
{
    std::shared_ptr<RHIRenderTargetView> DeviceVulKan::CreateRenderTargetView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        // TODO: validate the texture and view description, and create a VkImageView-backed RTV.
        (void)texture;
        (void)desc;
        return nullptr;
    }

    void DeviceVulKan::DeleteRenderTargetView(std::shared_ptr<RHIRenderTargetView>& renderTargetView)
    {
        renderTargetView.reset();
    }

    std::shared_ptr<RHIDepthStencilView> DeviceVulKan::CreateDepthStencilView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        // TODO: validate the texture and view description, and create a VkImageView-backed DSV.
        (void)texture;
        (void)desc;
        return nullptr;
    }

    void DeviceVulKan::DeleteDepthStencilView(std::shared_ptr<RHIDepthStencilView>& depthStencilView)
    {
        depthStencilView.reset();
    }
}
