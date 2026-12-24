#pragma once

#include "RHIResource.h"
#include "Common/RHITypes.h"

#include <cstdint>

namespace RHI
{

    /**
     * @brief Dimensions a texture view addresses.
     *
     * Only shapes the current texture creation path can produce are listed: a 2D texture,
     * a 2D array, multisampled variants of both, and a 3D texture.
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
     * @brief Image aspect a texture view exposes.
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

        // First array layer addressed by the view.
        uint32_t BaseArrayLayer = 0;

        // Number of array layers; 0 means all remaining layers.
        uint32_t ArrayLayerCount = 0;

        // Image aspect exposed by the view; must be compatible with Format.
        RHIImageAspect Aspect = RHIImageAspect::Color;
    };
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
