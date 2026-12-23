#pragma once

#include "RHIResource.h"
#include "Common/RHITypes.h"

#include <cstdint>

namespace RHI
{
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
