#include "CommandListD3D12.h"
#include "FormatD3D12.h"

#include <limits>

namespace RHI
{
    namespace
    {
        constexpr uint64_t TextureBufferOffsetAlignment = 512;

        uint32_t NormalizeTextureCount(uint32_t value)
        {
            return value == 0 ? 1 : value;
        }

        uint32_t GetMipDimension(uint32_t dimension, uint32_t mipLevel)
        {
            if (mipLevel >= 32)
            {
                return 1;
            }
            const uint32_t mipDimension = dimension >> mipLevel;
            return mipDimension == 0 ? 1 : mipDimension;
        }

        TextureD3D12* GetD3D12Texture(RHITexture* pTexture, const char* functionName)
        {
            ThrowIf(pTexture == nullptr, std::string(functionName) + ": texture is null");
            TextureD3D12* pTextureD3D12 = SafeCast<TextureD3D12>(pTexture);
            ThrowIf(pTextureD3D12 == nullptr, std::string(functionName) + ": texture is not a D3D12 texture");
            return pTextureD3D12;
        }

        void ValidateBufferCopyHeapTypes(const RHIBuffer* pDstBuffer, const RHIBuffer* pSrcBuffer, const char* functionName)
        {
            ThrowIf(pDstBuffer->GetMemoryType() == RHIMemoryHeapType::Upload,
                std::string(functionName) + ": upload buffer cannot be a copy destination");
            ThrowIf(pSrcBuffer->GetMemoryType() == RHIMemoryHeapType::Readback,
                std::string(functionName) + ": readback buffer cannot be a copy source");
        }

        void ValidateBufferCopyRange(
            const RHIBuffer* pDstBuffer,
            uint64_t dstOffset,
            const RHIBuffer* pSrcBuffer,
            uint64_t srcOffset,
            uint64_t numBytes,
            const char* functionName)
        {
            const uint64_t dstSize = pDstBuffer->GetSize();
            const uint64_t srcSize = pSrcBuffer->GetSize();
            ThrowIf(dstOffset > dstSize || numBytes > dstSize - dstOffset,
                std::string(functionName) + ": destination buffer range is out of bounds");
            ThrowIf(srcOffset > srcSize || numBytes > srcSize - srcOffset,
                std::string(functionName) + ": source buffer range is out of bounds");
        }

        void ValidateTextureUsage(const RHITexture& texture, TextureUsage requiredUsage, const char* functionName)
        {
            const TextureDesc textureDesc = texture.GetDesc();
            ThrowIf(!EnumHasAnyFlags(textureDesc.Usage, requiredUsage),
                std::string(functionName) + ": texture usage does not allow the requested copy");
        }

        void ValidateTextureFormatForCopy(RHITextureFormat format, const char* functionName)
        {
            ThrowIf(IsDepthFormat(format),
                std::string(functionName) + ": depth-stencil texture copies are not supported");
            ThrowIf(IsCompressedFormat(format),
                std::string(functionName) + ": compressed texture copies are not supported");
            ThrowIf(GetTextureFormatBytesPerPixel(format) == 0,
                std::string(functionName) + ": texture format has no per-pixel size");
        }

        struct ResolvedTextureCopy
        {
            uint32_t Width = 0;
            uint32_t Height = 0;
            uint32_t Depth = 0;
            uint64_t RowPitch = 0;
            uint64_t SlicePitch = 0;
        };

        ResolvedTextureCopy ResolveTextureCopy(
            const RHITexture& texture,
            const RHIBuffer& buffer,
            const RHITextureCopyDesc& desc,
            const char* functionName)
        {
            const std::string prefix = std::string(functionName) + ": ";
            const TextureDesc textureDesc = texture.GetDesc();
            ValidateTextureFormatForCopy(textureDesc.Format, functionName);

            const uint32_t bytesPerPixel = GetTextureFormatBytesPerPixel(textureDesc.Format);
            const uint32_t mipLevels = NormalizeTextureCount(textureDesc.MipLevels);
            const uint32_t arrayLayers = NormalizeTextureCount(textureDesc.ArrayLayers);
            const uint32_t depth = NormalizeTextureCount(textureDesc.Depth);
            const uint32_t sampleCount = NormalizeTextureCount(textureDesc.SampleCount);

            // The current copy path only supports single-sampled textures; an MSAA texture
            // contains multiple samples per pixel and must be resolved to a single-sampled texture first.
            ThrowIf(sampleCount != 1, prefix + "multisampled texture copies are not supported");
            ThrowIf(desc.MipLevel >= mipLevels, prefix + "MipLevel is outside the texture");
            ThrowIf(desc.LayerCount == 0, prefix + "LayerCount must be non-zero");
            ThrowIf(desc.BaseArrayLayer >= arrayLayers || desc.LayerCount > arrayLayers - desc.BaseArrayLayer,
                prefix + "array layer range is outside the texture");

            const uint32_t mipWidth = GetMipDimension(textureDesc.Width, desc.MipLevel);
            const uint32_t mipHeight = GetMipDimension(textureDesc.Height, desc.MipLevel);
            const uint32_t mipDepth = GetMipDimension(depth, desc.MipLevel);
            const uint32_t width = desc.Width == 0 ? mipWidth : desc.Width;
            const uint32_t height = desc.Height == 0 ? mipHeight : desc.Height;
            const uint32_t copyDepth = desc.Depth == 0 ? mipDepth : desc.Depth;

            ThrowIf(desc.X > mipWidth || width > mipWidth - desc.X,
                prefix + "X/Width range is outside the mip level");
            ThrowIf(desc.Y > mipHeight || height > mipHeight - desc.Y,
                prefix + "Y/Height range is outside the mip level");
            ThrowIf(desc.Z > mipDepth || copyDepth > mipDepth - desc.Z,
                prefix + "Z/Depth range is outside the mip level");

            const uint64_t tightRowPitch = static_cast<uint64_t>(width) * bytesPerPixel;
            ThrowIf(desc.RowPitch == 0, prefix + "RowPitch must not be zero");
            ThrowIf(desc.RowPitch < tightRowPitch, prefix + "RowPitch is smaller than one tightly packed row");
            ThrowIf(desc.RowPitch % static_cast<uint64_t>(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT) != 0,
                prefix + "RowPitch must be aligned to D3D12_TEXTURE_DATA_PITCH_ALIGNMENT");
            ThrowIf(desc.RowPitch % bytesPerPixel != 0,
                prefix + "RowPitch must be a multiple of the pixel size");
            ThrowIf(desc.BufferOffset % TextureBufferOffsetAlignment != 0,
                prefix + "BufferOffset must be aligned to 512 bytes");

            const uint64_t tightSlicePitch = static_cast<uint64_t>(desc.RowPitch) * height;
            const uint32_t sliceCount = desc.LayerCount > 1 ? desc.LayerCount : copyDepth;
            uint64_t slicePitch = tightSlicePitch;

            if (sliceCount > 1)
            {
                ThrowIf(desc.SlicePitch == 0,
                    prefix + "SlicePitch must not be zero for multiple layers or depth slices");
                ThrowIf(desc.SlicePitch < tightSlicePitch,
                    prefix + "SlicePitch is smaller than one tightly packed slice");
                ThrowIf(desc.SlicePitch % desc.RowPitch != 0,
                    prefix + "SlicePitch must be a multiple of RowPitch");
                slicePitch = desc.SlicePitch;

                if (desc.LayerCount > 1)
                {
                    ThrowIf(copyDepth != 1, prefix + "array layer copies require a 2D texture");
                    ThrowIf(desc.SlicePitch % TextureBufferOffsetAlignment != 0,
                        prefix + "SlicePitch must be aligned to 512 bytes for array layer copies");
                }
                else
                {
                    ThrowIf(desc.SlicePitch != tightSlicePitch,
                        prefix + "3D texture copies require SlicePitch to match RowPitch * Height");
                }
            }
            // SlicePitch is not used for a single slice, so callers may leave it as 0.

            uint64_t requiredBytes = tightSlicePitch;
            if (sliceCount > 1)
            {
                const uint64_t strideCount = static_cast<uint64_t>(sliceCount - 1);
                if (slicePitch > ((std::numeric_limits<uint64_t>::max)() - tightSlicePitch) / strideCount)
                {
                    ThrowErrorMessage(prefix + "texture copy size overflows");
                }
                requiredBytes = strideCount * slicePitch + tightSlicePitch;
            }
            ThrowIf(desc.BufferOffset > buffer.GetSize() || requiredBytes > buffer.GetSize() - desc.BufferOffset,
                prefix + "buffer is too small for the requested texture copy");

            ResolvedTextureCopy result;
            result.Width = width;
            result.Height = height;
            result.Depth = copyDepth;
            result.RowPitch = desc.RowPitch;
            result.SlicePitch = slicePitch;
            return result;
        }

        void ValidateTextureCopyCompatibility(const RHITexture& dstTexture, const RHITexture& srcTexture, const char* functionName)
        {
            const TextureDesc dstDesc = dstTexture.GetDesc();
            const TextureDesc srcDesc = srcTexture.GetDesc();
            const std::string prefix = std::string(functionName) + ": ";

            ValidateTextureFormatForCopy(srcDesc.Format, functionName);
            ValidateTextureFormatForCopy(dstDesc.Format, functionName);
            ThrowIf(dstDesc.Format != srcDesc.Format, prefix + "texture formats must match");
            ThrowIf(dstDesc.Width != srcDesc.Width || dstDesc.Height != srcDesc.Height,
                prefix + "texture dimensions must match");
            ThrowIf(NormalizeTextureCount(dstDesc.Depth) != NormalizeTextureCount(srcDesc.Depth),
                prefix + "texture depth must match");
            ThrowIf(NormalizeTextureCount(dstDesc.MipLevels) != NormalizeTextureCount(srcDesc.MipLevels),
                prefix + "texture mip counts must match");
            ThrowIf(NormalizeTextureCount(dstDesc.ArrayLayers) != NormalizeTextureCount(srcDesc.ArrayLayers),
                prefix + "texture array layer counts must match");
            // Copies between textures also do not support MSAA textures;
            // MSAA results must be resolved to a single-sampled texture first.
            ThrowIf(NormalizeTextureCount(dstDesc.SampleCount) != 1 || NormalizeTextureCount(srcDesc.SampleCount) != 1,
                prefix + "multisampled texture copies are not supported");
        }
    }

    void CommandListD3D12::CopyBufferToBuffer(RHIBuffer* pDstBuffer, RHIBuffer* pSrcBuffer)
    {
        const char* functionName = "CommandListD3D12::CopyBufferToBuffer";
        ThrowIf(pDstBuffer == nullptr || pSrcBuffer == nullptr, std::string(functionName) + ": buffer is null");
        ThrowIf(pDstBuffer->GetSize() != pSrcBuffer->GetSize(),
            std::string(functionName) + ": source and destination buffers must have the same size");

        CopyBufferRegion(pDstBuffer, 0, pSrcBuffer, 0, pDstBuffer->GetSize());
    }

    void CommandListD3D12::CopyBufferToTexture(RHITexture* pDstTexture, RHIBuffer* pSrcBuffer, const RHITextureCopyDesc& desc)
    {
        const char* functionName = "CommandListD3D12::CopyBufferToTexture";
        ThrowIf(pDstTexture == nullptr || pSrcBuffer == nullptr,
            std::string(functionName) + ": buffer or texture is null");
        ThrowIf(pSrcBuffer->GetMemoryType() == RHIMemoryHeapType::Readback,
            std::string(functionName) + ": readback buffer cannot be a copy source");
        ValidateTextureUsage(*pDstTexture, TextureUsage::CopyDest, functionName);

        TextureD3D12* pDstTextureD3D12 = GetD3D12Texture(pDstTexture, functionName);
        ID3D12Resource* pSrcResource = GetD3D12BufferResource(pSrcBuffer);
        ThrowIf(pSrcResource == nullptr, std::string(functionName) + ": buffer is not a D3D12 buffer");
        ThrowIf(pDstTextureD3D12->GetResource() == nullptr,
            std::string(functionName) + ": destination texture has no native resource");

        const ResolvedTextureCopy layout = ResolveTextureCopy(*pDstTexture, *pSrcBuffer, desc, functionName);
        const TextureDesc dstDesc = pDstTexture->GetDesc();
        const uint32_t mipLevels = NormalizeTextureCount(dstDesc.MipLevels);
        const uint32_t arrayLayers = NormalizeTextureCount(dstDesc.ArrayLayers);
        const DXGI_FORMAT format = ToDXGIFormat(dstDesc.Format);
        ThrowIf(format == DXGI_FORMAT_UNKNOWN, std::string(functionName) + ": texture format is not supported by D3D12");

        for (uint32_t layer = 0; layer < desc.LayerCount; ++layer)
        {
            const uint64_t layerBufferOffset = desc.BufferOffset +
                (desc.LayerCount > 1 ? static_cast<uint64_t>(layer) * layout.SlicePitch : 0);

            D3D12_TEXTURE_COPY_LOCATION dstLocation{};
            dstLocation.pResource = pDstTextureD3D12->GetResource();
            dstLocation.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dstLocation.SubresourceIndex = D3D12CalcSubresource(
                desc.MipLevel, desc.BaseArrayLayer + layer, 0, mipLevels, arrayLayers);

            D3D12_TEXTURE_COPY_LOCATION srcLocation{};
            srcLocation.pResource = pSrcResource;
            srcLocation.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            srcLocation.PlacedFootprint.Offset = layerBufferOffset;
            srcLocation.PlacedFootprint.Footprint.Format = format;
            srcLocation.PlacedFootprint.Footprint.Width = layout.Width;
            srcLocation.PlacedFootprint.Footprint.Height = layout.Height;
            srcLocation.PlacedFootprint.Footprint.Depth = layout.Depth;
            srcLocation.PlacedFootprint.Footprint.RowPitch = static_cast<UINT>(layout.RowPitch);

            m_pCommandList->CopyTextureRegion(&dstLocation, desc.X, desc.Y, desc.Z, &srcLocation, nullptr);
        }
    }

    void CommandListD3D12::CopyTextureToBuffer(RHIBuffer* pDstBuffer, RHITexture* pSrcTexture, const RHITextureCopyDesc& desc)
    {
        const char* functionName = "CommandListD3D12::CopyTextureToBuffer";
        ThrowIf(pDstBuffer == nullptr || pSrcTexture == nullptr,
            std::string(functionName) + ": buffer or texture is null");
        ThrowIf(pDstBuffer->GetMemoryType() == RHIMemoryHeapType::Upload,
            std::string(functionName) + ": upload buffer cannot be a copy destination");
        ValidateTextureUsage(*pSrcTexture, TextureUsage::CopySource, functionName);

        TextureD3D12* pSrcTextureD3D12 = GetD3D12Texture(pSrcTexture, functionName);
        ID3D12Resource* pDstResource = GetD3D12BufferResource(pDstBuffer);
        ThrowIf(pDstResource == nullptr, std::string(functionName) + ": buffer is not a D3D12 buffer");
        ThrowIf(pSrcTextureD3D12->GetResource() == nullptr,
            std::string(functionName) + ": source texture has no native resource");

        const ResolvedTextureCopy layout = ResolveTextureCopy(*pSrcTexture, *pDstBuffer, desc, functionName);
        const TextureDesc srcDesc = pSrcTexture->GetDesc();
        const uint32_t mipLevels = NormalizeTextureCount(srcDesc.MipLevels);
        const uint32_t arrayLayers = NormalizeTextureCount(srcDesc.ArrayLayers);
        const DXGI_FORMAT format = ToDXGIFormat(srcDesc.Format);
        ThrowIf(format == DXGI_FORMAT_UNKNOWN, std::string(functionName) + ": texture format is not supported by D3D12");

        D3D12_BOX srcBox{};
        srcBox.left = desc.X;
        srcBox.top = desc.Y;
        srcBox.front = desc.Z;
        srcBox.right = desc.X + layout.Width;
        srcBox.bottom = desc.Y + layout.Height;
        srcBox.back = desc.Z + layout.Depth;

        for (uint32_t layer = 0; layer < desc.LayerCount; ++layer)
        {
            const uint64_t layerBufferOffset = desc.BufferOffset +
                (desc.LayerCount > 1 ? static_cast<uint64_t>(layer) * layout.SlicePitch : 0);

            D3D12_TEXTURE_COPY_LOCATION dstLocation{};
            dstLocation.pResource = pDstResource;
            dstLocation.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dstLocation.PlacedFootprint.Offset = layerBufferOffset;
            dstLocation.PlacedFootprint.Footprint.Format = format;
            dstLocation.PlacedFootprint.Footprint.Width = layout.Width;
            dstLocation.PlacedFootprint.Footprint.Height = layout.Height;
            dstLocation.PlacedFootprint.Footprint.Depth = layout.Depth;
            dstLocation.PlacedFootprint.Footprint.RowPitch = static_cast<UINT>(layout.RowPitch);

            D3D12_TEXTURE_COPY_LOCATION srcLocation{};
            srcLocation.pResource = pSrcTextureD3D12->GetResource();
            srcLocation.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            srcLocation.SubresourceIndex = D3D12CalcSubresource(
                desc.MipLevel, desc.BaseArrayLayer + layer, 0, mipLevels, arrayLayers);

            m_pCommandList->CopyTextureRegion(&dstLocation, 0, 0, 0, &srcLocation, &srcBox);
        }
    }

    void CommandListD3D12::CopyTextureToTexture(RHITexture* pDstTexture, RHITexture* pSrcTexture)
    {
        const char* functionName = "CommandListD3D12::CopyTextureToTexture";
        ThrowIf(pDstTexture == nullptr || pSrcTexture == nullptr,
            std::string(functionName) + ": texture is null");
        ValidateTextureUsage(*pDstTexture, TextureUsage::CopyDest, functionName);
        ValidateTextureUsage(*pSrcTexture, TextureUsage::CopySource, functionName);
        ValidateTextureCopyCompatibility(*pDstTexture, *pSrcTexture, functionName);

        TextureD3D12* pDstTextureD3D12 = GetD3D12Texture(pDstTexture, functionName);
        TextureD3D12* pSrcTextureD3D12 = GetD3D12Texture(pSrcTexture, functionName);
        ThrowIf(pDstTextureD3D12->GetResource() == nullptr || pSrcTextureD3D12->GetResource() == nullptr,
            std::string(functionName) + ": texture has no native resource");

        m_pCommandList->CopyResource(pDstTextureD3D12->GetResource(), pSrcTextureD3D12->GetResource());
    }

    void CommandListD3D12::CopyBufferRegion(RHIBuffer* pDstBuffer, uint64_t dstOffset, RHIBuffer* pSrcBuffer, uint64_t srcOffset, uint64_t numBytes)
    {
        const char* functionName = "CommandListD3D12::CopyBufferRegion";
        ThrowIf(pDstBuffer == nullptr || pSrcBuffer == nullptr, std::string(functionName) + ": buffer is null");
        ValidateBufferCopyHeapTypes(pDstBuffer, pSrcBuffer, functionName);
        ValidateBufferCopyRange(pDstBuffer, dstOffset, pSrcBuffer, srcOffset, numBytes, functionName);
        if (numBytes == 0)
        {
            return;
        }

        ID3D12Resource* pDstResource = GetD3D12BufferResource(pDstBuffer);
        ID3D12Resource* pSrcResource = GetD3D12BufferResource(pSrcBuffer);
        ThrowIf(pDstResource == nullptr || pSrcResource == nullptr,
            std::string(functionName) + ": buffer is not a D3D12 buffer");

        m_pCommandList->CopyBufferRegion(pDstResource, dstOffset, pSrcResource, srcOffset, numBytes);
    }
}