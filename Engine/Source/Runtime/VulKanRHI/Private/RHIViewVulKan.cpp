#include "RHIVulKan.h"
#include "RHIResourceVulKan.h"
#include "VulkanStateConversion.h"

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
            TextureVulKan*& outTexture,
            ResolvedTextureViewDesc& outResolved)
        {
            outTexture = SafeCast<TextureVulKan>(texture);
            if (outTexture == nullptr || outTexture->GetImage() == VK_NULL_HANDLE)
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": texture is null or not a Vulkan texture");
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

            if (outTexture->GetVkFormat() == VK_FORMAT_UNDEFINED)
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": texture has no Vulkan format");
                return false;
            }

            return true;
        }

        VkImageView CreateAttachmentImageView(
            VkDevice device,
            const char* functionName,
            const TextureVulKan* texture,
            const ResolvedTextureViewDesc& resolved)
        {
            VkImageViewCreateInfo viewInfo{};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = texture->GetImage();
            viewInfo.viewType = ToVkImageViewType(resolved.ViewType);
            viewInfo.format = texture->GetVkFormat();
            viewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.subresourceRange.aspectMask = ToVkImageAspectMask(resolved.Aspect, resolved.Format);
            viewInfo.subresourceRange.baseMipLevel = resolved.BaseMipLevel;
            viewInfo.subresourceRange.levelCount = resolved.MipLevelCount;
            viewInfo.subresourceRange.baseArrayLayer = resolved.BaseArrayLayer;
            viewInfo.subresourceRange.layerCount = resolved.ArrayLayerCount;

            VkImageView imageView = VK_NULL_HANDLE;
            const VkResult result = vkCreateImageView(device, &viewInfo, nullptr, &imageView);
            if (result != VK_SUCCESS)
            {
                Core::ErrorCapture::Capture(std::string(functionName) + ": vkCreateImageView failed");
                return VK_NULL_HANDLE;
            }

            return imageView;
        }
    }

    std::shared_ptr<RHIRenderTargetView> DeviceVulKan::CreateRenderTargetView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        TextureVulKan* textureVulKan = nullptr;
        ResolvedTextureViewDesc resolved{};
        if (!ResolveAttachmentView("CreateRenderTargetView", texture, TextureUsage::RenderTarget, false,
            desc, textureVulKan, resolved))
        {
            return nullptr;
        }

        const VkImageView imageView = CreateAttachmentImageView(m_Device, "CreateRenderTargetView", textureVulKan, resolved);
        if (imageView == VK_NULL_HANDLE)
        {
            return nullptr;
        }

        const TextureDesc& textureDesc = textureVulKan->GetDesc();
        return std::make_shared<RenderTargetViewVulKan>(
            imageView, textureDesc.Width, textureDesc.Height, GetDevice(), resolved.Format, resolved.Aspect);
    }

    void DeviceVulKan::DeleteRenderTargetView(std::shared_ptr<RHIRenderTargetView>& renderTargetView)
    {
        renderTargetView.reset();
    }

    std::shared_ptr<RHIDepthStencilView> DeviceVulKan::CreateDepthStencilView(
        RHITexture* texture, const TextureViewDesc& desc)
    {
        TextureVulKan* textureVulKan = nullptr;
        ResolvedTextureViewDesc resolved{};
        if (!ResolveAttachmentView("CreateDepthStencilView", texture, TextureUsage::DepthStencil, true,
            desc, textureVulKan, resolved))
        {
            return nullptr;
        }

        const VkImageView imageView = CreateAttachmentImageView(m_Device, "CreateDepthStencilView", textureVulKan, resolved);
        if (imageView == VK_NULL_HANDLE)
        {
            return nullptr;
        }

        const TextureDesc& textureDesc = textureVulKan->GetDesc();
        return std::make_shared<DepthStencilViewVulKan>(
            imageView, textureDesc.Width, textureDesc.Height, GetDevice(), resolved.Format, resolved.Aspect);
    }

    void DeviceVulKan::DeleteDepthStencilView(std::shared_ptr<RHIDepthStencilView>& depthStencilView)
    {
        depthStencilView.reset();
    }
}
