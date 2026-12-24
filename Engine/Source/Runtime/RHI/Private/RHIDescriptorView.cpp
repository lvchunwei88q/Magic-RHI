#include "RHIDescriptorView.h"

namespace RHI
{
    bool ResolveTextureViewDesc(const TextureDesc& ResourceDesc,
                                const TextureViewDesc& ViewDesc,
                                bool bSingleMipView,
                                ResolvedTextureViewDesc& OutResolved,
                                std::string& OutError)
    {
        const uint32_t depth = ResourceDesc.Depth == 0 ? 1 : ResourceDesc.Depth;
        const uint32_t mipLevels = ResourceDesc.MipLevels == 0 ? 1 : ResourceDesc.MipLevels;
        const uint32_t arrayLayers = ResourceDesc.ArrayLayers == 0 ? 1 : ResourceDesc.ArrayLayers;
        const uint32_t sampleCount = ResourceDesc.SampleCount == 0 ? 1 : ResourceDesc.SampleCount;

        const RHITextureFormat format = ViewDesc.Format == RHITextureFormat::Unknown
            ? ResourceDesc.Format
            : ViewDesc.Format;
        if (format == RHITextureFormat::Unknown)
        {
            OutError = "TextureViewDesc.Format is Unknown and the texture has no format";
            return false;
        }
        if (format != ResourceDesc.Format)
        {
            OutError = "TextureViewDesc.Format must match the texture format; format reinterpretation is not supported yet";
            return false;
        }

        switch (ViewDesc.ViewType)
        {
        case TextureViewType::Texture2D:
            if (depth > 1 || arrayLayers > 1 || sampleCount > 1)
            {
                OutError = "Texture2D view requires a single-layer, single-sample 2D texture";
                return false;
            }
            break;
        case TextureViewType::Texture2DArray:
            if (depth > 1 || arrayLayers <= 1 || sampleCount > 1)
            {
                OutError = "Texture2DArray view requires a non-multisampled 2D array texture";
                return false;
            }
            break;
        case TextureViewType::Texture2DMS:
            if (depth > 1 || arrayLayers > 1 || sampleCount <= 1)
            {
                OutError = "Texture2DMS view requires a single-layer multisampled 2D texture";
                return false;
            }
            break;
        case TextureViewType::Texture2DMSArray:
            if (depth > 1 || arrayLayers <= 1 || sampleCount <= 1)
            {
                OutError = "Texture2DMSArray view requires a multisampled 2D array texture";
                return false;
            }
            break;
        case TextureViewType::Texture3D:
            if (depth <= 1 || arrayLayers > 1 || sampleCount > 1)
            {
                OutError = "Texture3D view requires a single-sample 3D texture";
                return false;
            }
            break;
        default:
            OutError = "TextureViewDesc.ViewType is not a supported texture view type";
            return false;
        }

        const bool bIsDepth = IsDepthFormat(format);
        const bool bIsStencil = IsStencilFormat(format);
        switch (ViewDesc.Aspect)
        {
        case RHIImageAspect::Color:
            if (bIsDepth)
            {
                OutError = "Color aspect is not valid for a depth or depth-stencil format";
                return false;
            }
            break;
        case RHIImageAspect::Depth:
            if (!bIsDepth)
            {
                OutError = "Depth aspect requires a depth or depth-stencil format";
                return false;
            }
            break;
        case RHIImageAspect::Stencil:
            if (!bIsStencil)
            {
                OutError = "Stencil aspect requires a format with a stencil component";
                return false;
            }
            break;
        case RHIImageAspect::DepthStencil:
            if (!bIsDepth || !bIsStencil)
            {
                OutError = "DepthStencil aspect requires a combined depth-stencil format";
                return false;
            }
            break;
        default:
            OutError = "TextureViewDesc.Aspect is not a supported image aspect";
            return false;
        }

        if (ViewDesc.BaseMipLevel >= mipLevels)
        {
            OutError = "TextureViewDesc.BaseMipLevel is outside the texture's mip levels";
            return false;
        }

        uint32_t mipLevelCount = 0;
        if (bSingleMipView)
        {
            if (ViewDesc.MipLevelCount > 1)
            {
                OutError = "single-mip views (UAV/RTV/DSV) cannot cover more than one mip level";
                return false;
            }
            mipLevelCount = 1;
        }
        else
        {
            const uint32_t remainingMips = mipLevels - ViewDesc.BaseMipLevel;
            mipLevelCount = ViewDesc.MipLevelCount == 0 ? remainingMips : ViewDesc.MipLevelCount;
            if (mipLevelCount > remainingMips)
            {
                OutError = "TextureViewDesc mip range exceeds the texture's mip levels";
                return false;
            }
        }

        if (ViewDesc.BaseArrayLayer >= arrayLayers)
        {
            OutError = "TextureViewDesc.BaseArrayLayer is outside the texture's array layers";
            return false;
        }
        const uint32_t remainingLayers = arrayLayers - ViewDesc.BaseArrayLayer;
        const uint32_t arrayLayerCount = ViewDesc.ArrayLayerCount == 0 ? remainingLayers : ViewDesc.ArrayLayerCount;
        if (arrayLayerCount > remainingLayers)
        {
            OutError = "TextureViewDesc array layer range exceeds the texture's array layers";
            return false;
        }

        OutResolved.ViewType = ViewDesc.ViewType;
        OutResolved.Format = format;
        OutResolved.BaseMipLevel = ViewDesc.BaseMipLevel;
        OutResolved.MipLevelCount = mipLevelCount;
        OutResolved.BaseArrayLayer = ViewDesc.BaseArrayLayer;
        OutResolved.ArrayLayerCount = arrayLayerCount;
        OutResolved.Aspect = ViewDesc.Aspect;
        return true;
    }
}
