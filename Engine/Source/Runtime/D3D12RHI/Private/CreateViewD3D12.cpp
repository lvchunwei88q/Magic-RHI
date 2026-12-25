#include "DeviceD3D12.h"
#include "ResourceD3D12.h"

#include <Common/Checker.h>

namespace RHI
{
    namespace
    {
        bool ResolveAttachmentView(
            const char* functionName,
            RHITexture* texture,
            TextureUsage requiredUsage,
            bool bDepthStencil,
            const TextureViewDesc& viewDesc,
            TextureD3D12*& outTexture,
            ResolvedTextureViewDesc& outResolved,
            DXGI_FORMAT& outFormat)
        {
            outTexture = SafeCast<TextureD3D12>(texture);
            if (outTexture == nullptr || outTexture->GetResource() == nullptr)
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": texture is null or not a D3D12 texture");
                return false;
            }

            const TextureDesc& resourceDesc = outTexture->GetDesc();
            if (!EnumHasAnyFlags(resourceDesc.Usage, requiredUsage))
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": texture was not created with the required usage flag");
                return false;
            }

            std::string error;
            if (!ResolveTextureViewDesc(resourceDesc, viewDesc, true, outResolved, error))
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": " + error);
                return false;
            }

            if (outResolved.ViewType == TextureViewType::Texture3D)
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": 3D texture views cannot be used as attachments");
                return false;
            }

            if (bDepthStencil)
            {
                if (outResolved.Aspect == RHIImageAspect::Color)
                {
                    Core::ErrorCapture::Capture(std::string(functionName) + ": depth-stencil views require a depth or depth-stencil aspect");
                    return false;
                }
            }
            else if (outResolved.Aspect != RHIImageAspect::Color)
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": render target views require the color aspect");
                return false;
            }

            outFormat = ToDXGIFormat(outResolved.Format);
            if (outFormat == DXGI_FORMAT_UNKNOWN)
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": view format has no D3D12 equivalent");
                return false;
            }

            return true;
        }

        D3D12_RENDER_TARGET_VIEW_DESC BuildRenderTargetViewDesc(
            const ResolvedTextureViewDesc& resolved, DXGI_FORMAT format)
        {
            D3D12_RENDER_TARGET_VIEW_DESC desc{};
            desc.Format = format;

            switch (resolved.ViewType)
            {
            case TextureViewType::Texture2D:
                desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
                desc.Texture2D.MipSlice = resolved.BaseMipLevel;
                break;
            case TextureViewType::Texture2DArray:
                desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
                desc.Texture2DArray.MipSlice = resolved.BaseMipLevel;
                desc.Texture2DArray.FirstArraySlice = resolved.BaseArrayLayer;
                desc.Texture2DArray.ArraySize = resolved.ArrayLayerCount;
                break;
            case TextureViewType::Texture2DMS:
                desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMS;
                break;
            case TextureViewType::Texture2DMSArray:
                desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMSARRAY;
                desc.Texture2DMSArray.FirstArraySlice = resolved.BaseArrayLayer;
                desc.Texture2DMSArray.ArraySize = resolved.ArrayLayerCount;
                break;
            default:
                break;
            }

            return desc;
        }

        D3D12_DEPTH_STENCIL_VIEW_DESC BuildDepthStencilViewDesc(
            const ResolvedTextureViewDesc& resolved, DXGI_FORMAT format)
        {
            D3D12_DEPTH_STENCIL_VIEW_DESC desc{};
            desc.Format = format;
            desc.Flags = D3D12_DSV_FLAG_NONE;

            switch (resolved.ViewType)
            {
            case TextureViewType::Texture2D:
                desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
                desc.Texture2D.MipSlice = resolved.BaseMipLevel;
                break;
            case TextureViewType::Texture2DArray:
                desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
                desc.Texture2DArray.MipSlice = resolved.BaseMipLevel;
                desc.Texture2DArray.FirstArraySlice = resolved.BaseArrayLayer;
                desc.Texture2DArray.ArraySize = resolved.ArrayLayerCount;
                break;
            case TextureViewType::Texture2DMS:
                desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DMS;
                break;
            case TextureViewType::Texture2DMSArray:
                desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DMSARRAY;
                desc.Texture2DMSArray.FirstArraySlice = resolved.BaseArrayLayer;
                desc.Texture2DMSArray.ArraySize = resolved.ArrayLayerCount;
                break;
            default:
                break;
            }

            return desc;
        }
    }

    std::shared_ptr<RHIRenderTargetView> DeviceD3D12::CreateRenderTargetView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        TextureD3D12* textureD3D12 = nullptr;
        ResolvedTextureViewDesc resolved{};
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
        if (!ResolveAttachmentView("CreateRenderTargetView", texture, TextureUsage::RenderTarget, false,
            desc, textureD3D12, resolved, format))
        {
            return nullptr;
        }

        ViewDescriptorSlotD3D12 slot{};
        if (!AllocateRenderTargetViewSlot(slot))
        {
            return nullptr;
        }

        const D3D12_RENDER_TARGET_VIEW_DESC viewDesc = BuildRenderTargetViewDesc(resolved, format);
        m_pDevice->CreateRenderTargetView(textureD3D12->GetResource(), &viewDesc, slot.CPUHandle);

        const TextureDesc& textureDesc = textureD3D12->GetDesc();
        return std::make_shared<RenderTargetViewD3D12>(
            slot, m_RTVViewSlotPool.get(), textureDesc.Width, textureDesc.Height, resolved.Format, resolved.Aspect);
    }

    void DeviceD3D12::DeleteRenderTargetView(std::shared_ptr<RHIRenderTargetView>& renderTargetView)
    {
        renderTargetView.reset();
    }

    std::shared_ptr<RHIDepthStencilView> DeviceD3D12::CreateDepthStencilView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        TextureD3D12* textureD3D12 = nullptr;
        ResolvedTextureViewDesc resolved{};
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
        if (!ResolveAttachmentView("CreateDepthStencilView", texture, TextureUsage::DepthStencil, true,
            desc, textureD3D12, resolved, format))
        {
            return nullptr;
        }

        ViewDescriptorSlotD3D12 slot{};
        if (!AllocateDepthStencilViewSlot(slot))
        {
            return nullptr;
        }

        const D3D12_DEPTH_STENCIL_VIEW_DESC viewDesc = BuildDepthStencilViewDesc(resolved, format);
        m_pDevice->CreateDepthStencilView(textureD3D12->GetResource(), &viewDesc, slot.CPUHandle);

        const TextureDesc& textureDesc = textureD3D12->GetDesc();
        return std::make_shared<DepthStencilViewD3D12>(
            slot, m_DSVViewSlotPool.get(), textureDesc.Width, textureDesc.Height, resolved.Format, resolved.Aspect);
    }

    void DeviceD3D12::DeleteDepthStencilView(std::shared_ptr<RHIDepthStencilView>& depthStencilView)
    {
        depthStencilView.reset();
    }
}
