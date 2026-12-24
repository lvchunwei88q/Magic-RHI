#include "RHID3D12.h"

namespace RHI
{
    std::shared_ptr<RHIRenderTargetView> DeviceD3D12::CreateRenderTargetView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        // TODO: allocate an RTV slot from m_RTVViewSlotPool, validate the texture and view description,
        // create the D3D12 render target view, and return a view object that owns the slot.
        (void)texture;
        (void)desc;
        return nullptr;
    }

    void DeviceD3D12::DeleteRenderTargetView(std::shared_ptr<RHIRenderTargetView>& renderTargetView)
    {
        renderTargetView.reset();
    }

    std::shared_ptr<RHIDepthStencilView> DeviceD3D12::CreateDepthStencilView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        // TODO: allocate a DSV slot from m_DSVViewSlotPool, validate the texture and view description,
        // create the D3D12 depth stencil view, and return a view object that owns the slot.
        (void)texture;
        (void)desc;
        return nullptr;
    }

    void DeviceD3D12::DeleteDepthStencilView(std::shared_ptr<RHIDepthStencilView>& depthStencilView)
    {
        depthStencilView.reset();
    }
}
