#pragma once

#include "RHIResource.h"
#include "Common/RHITypes.h"

#include <cstdint>
#include <string>

namespace RHI
{
    /**
     * @brief Dimensions a texture view addresses.
     *
     * Only shapes the current texture creation path can produce are listed: a 2D texture,
     * a 2D array, multisampled variants of both, and a 3D texture. 1D and cube resources
     * are not supported yet, so exposing matching view types would promise capabilities
     * the backends cannot back.
     */
    enum class TextureViewType : uint8_t
    {
        Texture2D,
        Texture2DArray,
        Texture2DMS,
        Texture2DMSArray,
        Texture3D
    };

    /**
     * @brief Image aspect a texture view exposes (color / depth / stencil).
     *
     * Roughly mirrors VkImageAspectFlags. Color is only valid for color formats,
     * Depth for depth (and depth-stencil) formats, Stencil for formats with a stencil
     * component, and DepthStencil for combined depth-stencil formats.
     */
    enum class RHIImageAspect : uint8_t
    {
        Color,
        Depth,
        Stencil,
        DepthStencil
    };

    /**
     * @brief Explicit description of a texture view.
     *
     * The view describes the subresource range the backend actually binds. Zero counts
     * mean "all remaining" for SRV-style views; for single-mip views (UAV, and later
     * RTV/DSV), MipLevelCount 0 means one mip at BaseMipLevel because D3D12 cannot
     * address a mip range there.
     */
    struct TextureViewDesc
    {
        // Dimensions the view is created with; must match the texture shape.
        TextureViewType ViewType = TextureViewType::Texture2D;

        // View format; Unknown uses the texture's own format.
        RHITextureFormat Format = RHITextureFormat::Unknown;

        // First mip level addressed by the view.
        uint32_t BaseMipLevel = 0;

        // Number of mip levels; 0 means all remaining mips (one mip for single-mip views).
        uint32_t MipLevelCount = 0;

        // First array layer addressed by the view (3D depth slice where applicable).
        uint32_t BaseArrayLayer = 0;

        // Number of array layers; 0 means all remaining layers.
        uint32_t ArrayLayerCount = 0;

        // Image aspect exposed by the view; must be compatible with Format.
        RHIImageAspect Aspect = RHIImageAspect::Color;
    };

    /**
     * @brief TextureViewDesc with defaults and counts resolved against a texture.
     */
    struct ResolvedTextureViewDesc
    {
        TextureViewType ViewType = TextureViewType::Texture2D;
        RHITextureFormat Format = RHITextureFormat::Unknown;
        uint32_t BaseMipLevel = 0;
        uint32_t MipLevelCount = 1;
        uint32_t BaseArrayLayer = 0;
        uint32_t ArrayLayerCount = 1;
        RHIImageAspect Aspect = RHIImageAspect::Color;
    };

    /**
     * @brief Validate a texture view description and resolve zero-valued ranges.
     *
     * Both backends share this validation so there is one answer to "which view
     * descriptions are legal".
     * @param ResourceDesc Description of the texture the view is created from.
     * @param ViewDesc Caller-provided view description.
     * @param bSingleMipView Whether the view addresses one mip level (UAV, and later RTV/DSV).
     * @param OutResolved On success, receives explicit counts and the effective format.
     * @param OutError On failure, receives a readable reason.
     * @return true when the description is valid.
     */
    RHI_API bool ResolveTextureViewDesc(const TextureDesc& ResourceDesc,
                                        const TextureViewDesc& ViewDesc,
                                        bool bSingleMipView,
                                        ResolvedTextureViewDesc& OutResolved,
                                        std::string& OutError);

    /**
     * @brief Constant buffer view description.
     */
    struct ConstantBufferViewDesc
    {
        // Buffer the view points to.
        RHIBuffer* Buffer = nullptr;

        // Byte offset within the buffer.
        uint64_t Offset = 0;

        // Number of bytes covered by the view; 0 means the remaining size.
        uint64_t SizeInBytes = 0;
    };

    /**
     * @brief Shader resource view description.
     */
    struct ShaderResourceViewDesc
    {
        // Buffer the view points to; mutually exclusive with Texture.
        RHIBuffer* Buffer = nullptr;

        // Texture the view points to; mutually exclusive with Buffer.
        RHITexture* Texture = nullptr;

        // Byte offset within the buffer.
        uint64_t Offset = 0;

        // Number of bytes covered by the view; 0 means the remaining size.
        uint64_t SizeInBytes = 0;

        // Range and format of a texture view; ignored for buffer views.
        TextureViewDesc TextureView;
    };

    /**
     * @brief Unordered access view description.
     */
    struct UnorderedAccessViewDesc
    {
        // Buffer the view points to; mutually exclusive with Texture.
        RHIBuffer* Buffer = nullptr;

        // Texture the view points to; mutually exclusive with Buffer.
        RHITexture* Texture = nullptr;

        // Byte offset within the buffer.
        uint64_t Offset = 0;

        // Number of bytes covered by the view; 0 means the remaining size.
        uint64_t SizeInBytes = 0;

        // Range and format of a texture view; ignored for buffer views.
        TextureViewDesc TextureView;
    };

    /**
     * @brief
     */
    enum class SamplerFilter : uint8_t
    {
    	Point,
    	Bilinear,
    	Trilinear,
    	Anisotropic
    };

    /**
     * @brief
     */
    enum class SamplerAddressMode : uint8_t
    {
    	Wrap,
    	Mirror,
    	Clamp,
    	Border,
    	MirrorOnce
    };

    /**
     * @brief Sampler state descriptor.
     */
    struct SamplerStateDesc
    {
        SamplerFilter Filter = SamplerFilter::Bilinear;
        SamplerAddressMode AddressU = SamplerAddressMode::Wrap;
        SamplerAddressMode AddressV = SamplerAddressMode::Wrap;
        SamplerAddressMode AddressW = SamplerAddressMode::Wrap;
        float MipLODBias = 0.0f;
        uint32_t MaxAnisotropy = 1;
        RHICompareFunc ComparisonFunc = RHICompareFunc::Never;
        float BorderColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float MinLOD = 0.0f;
        float MaxLOD = 3.402823466e+38f;
    };
}
