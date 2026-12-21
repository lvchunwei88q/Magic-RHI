#pragma once

#include "RHIResource.h"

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
}