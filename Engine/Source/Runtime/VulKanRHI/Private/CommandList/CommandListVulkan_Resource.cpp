#include "CommandListVulkan.h"

#include <limits>

namespace RHI
{
    namespace
    {
        constexpr uint32_t TextureRowPitchAlignment = 256;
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

        TextureVulkan* GetVulkanTexture(RHITexture* pTexture, const char* functionName)
        {
            ThrowIf(pTexture == nullptr, std::string(functionName) + ": texture is null");
            TextureVulkan* pTextureVulkan = SafeCast<TextureVulkan>(pTexture);
            ThrowIf(pTextureVulkan == nullptr, std::string(functionName) + ": texture is not a Vulkan texture");
            return pTextureVulkan;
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
            uint32_t BytesPerPixel = 0;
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
            ThrowIf(desc.RowPitch % TextureRowPitchAlignment != 0,
                prefix + "RowPitch must be aligned to 256 bytes");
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
                ThrowIf(desc.SlicePitch / desc.RowPitch > (std::numeric_limits<uint32_t>::max)(),
                    prefix + "SlicePitch is too large for a Vulkan buffer image copy");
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
            result.BytesPerPixel = bytesPerPixel;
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

        void RecordReadbackHostBarrier(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize size)
        {
            VkBufferMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.buffer = buffer;
            barrier.offset = offset;
            barrier.size = size;
            vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &barrier, 0, nullptr);
        }

        void CopyBufferRangeVulkan(
            VkCommandBuffer commandBuffer,
            RHIBuffer* pDstBuffer,
            uint64_t dstOffset,
            RHIBuffer* pSrcBuffer,
            uint64_t srcOffset,
            uint64_t numBytes,
            const char* functionName)
        {
            if (numBytes == 0)
            {
                return;
            }

            const VkBuffer dstBuffer = GetVulkanBufferHandle(pDstBuffer);
            const VkBuffer srcBuffer = GetVulkanBufferHandle(pSrcBuffer);
            ThrowIf(dstBuffer == VK_NULL_HANDLE || srcBuffer == VK_NULL_HANDLE,
                std::string(functionName) + ": buffer is not a Vulkan buffer");

            VkBufferCopy copyRegion{};
            copyRegion.srcOffset = static_cast<VkDeviceSize>(srcOffset);
            copyRegion.dstOffset = static_cast<VkDeviceSize>(dstOffset);
            copyRegion.size = static_cast<VkDeviceSize>(numBytes);

            vkCmdCopyBuffer(commandBuffer, srcBuffer, dstBuffer, 1, &copyRegion);

            if (pDstBuffer->GetMemoryType() == RHIMemoryHeapType::Readback)
            {
                RecordReadbackHostBarrier(
                    commandBuffer, dstBuffer,
                    static_cast<VkDeviceSize>(dstOffset), static_cast<VkDeviceSize>(numBytes));
            }
        }

        VkBufferImageCopy MakeBufferImageCopy(
            const ResolvedTextureCopy& layout,
            const RHITextureCopyDesc& desc,
            uint32_t layerIndex)
        {
            const uint64_t layerBufferOffset = desc.BufferOffset +
                (desc.LayerCount > 1 ? static_cast<uint64_t>(layerIndex) * layout.SlicePitch : 0);

            VkBufferImageCopy copyRegion{};
            copyRegion.bufferOffset = layerBufferOffset;
            copyRegion.bufferRowLength = static_cast<uint32_t>(layout.RowPitch / layout.BytesPerPixel);
            copyRegion.bufferImageHeight = layout.Depth > 1
                ? static_cast<uint32_t>(layout.SlicePitch / layout.RowPitch)
                : 0;

            copyRegion.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            copyRegion.imageSubresource.mipLevel = desc.MipLevel;
            copyRegion.imageSubresource.baseArrayLayer = desc.BaseArrayLayer + layerIndex;
            copyRegion.imageSubresource.layerCount = 1;
            copyRegion.imageOffset = {
                static_cast<int32_t>(desc.X),
                static_cast<int32_t>(desc.Y),
                static_cast<int32_t>(desc.Z)
            };
            copyRegion.imageExtent = { layout.Width, layout.Height, layout.Depth };
            return copyRegion;
        }
    }

    void CommandListVulkan::CopyBufferToBuffer(RHIBuffer* pDstBuffer, RHIBuffer* pSrcBuffer)
    {
        const char* functionName = "CommandListVulkan::CopyBufferToBuffer";
        ThrowIf(pDstBuffer == nullptr || pSrcBuffer == nullptr, std::string(functionName) + ": buffer is null");
        ThrowIf(pDstBuffer->GetSize() != pSrcBuffer->GetSize(),
            std::string(functionName) + ": source and destination buffers must have the same size");

        CopyBufferRegion(pDstBuffer, 0, pSrcBuffer, 0, pDstBuffer->GetSize());
    }

    void CommandListVulkan::CopyBufferToTexture(RHITexture* pDstTexture, RHIBuffer* pSrcBuffer, const RHITextureCopyDesc& desc)
    {
        const char* functionName = "CommandListVulkan::CopyBufferToTexture";
        ThrowIf(pDstTexture == nullptr || pSrcBuffer == nullptr,
            std::string(functionName) + ": buffer or texture is null");
        ThrowIf(pSrcBuffer->GetMemoryType() == RHIMemoryHeapType::Readback,
            std::string(functionName) + ": readback buffer cannot be a copy source");
        ValidateTextureUsage(*pDstTexture, TextureUsage::CopyDest, functionName);

        TextureVulkan* pDstTextureVulkan = GetVulkanTexture(pDstTexture, functionName);
        const VkBuffer srcBuffer = GetVulkanBufferHandle(pSrcBuffer);
        ThrowIf(srcBuffer == VK_NULL_HANDLE, std::string(functionName) + ": buffer is not a Vulkan buffer");
        ThrowIf(pDstTextureVulkan->GetImage() == VK_NULL_HANDLE,
            std::string(functionName) + ": destination texture has no native image");

        const ResolvedTextureCopy layout = ResolveTextureCopy(*pDstTexture, *pSrcBuffer, desc, functionName);

        for (uint32_t layer = 0; layer < desc.LayerCount; ++layer)
        {
            const VkBufferImageCopy copyRegion = MakeBufferImageCopy(layout, desc, layer);
            vkCmdCopyBufferToImage(
                m_CommandBuffer,
                srcBuffer,
                pDstTextureVulkan->GetImage(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1, &copyRegion);
        }
    }

    void CommandListVulkan::CopyTextureToBuffer(RHIBuffer* pDstBuffer, RHITexture* pSrcTexture, const RHITextureCopyDesc& desc)
    {
        const char* functionName = "CommandListVulkan::CopyTextureToBuffer";
        ThrowIf(pDstBuffer == nullptr || pSrcTexture == nullptr,
            std::string(functionName) + ": buffer or texture is null");
        ThrowIf(pDstBuffer->GetMemoryType() == RHIMemoryHeapType::Upload,
            std::string(functionName) + ": upload buffer cannot be a copy destination");
        ValidateTextureUsage(*pSrcTexture, TextureUsage::CopySource, functionName);

        TextureVulkan* pSrcTextureVulkan = GetVulkanTexture(pSrcTexture, functionName);
        const VkBuffer dstBuffer = GetVulkanBufferHandle(pDstBuffer);
        ThrowIf(dstBuffer == VK_NULL_HANDLE, std::string(functionName) + ": buffer is not a Vulkan buffer");
        ThrowIf(pSrcTextureVulkan->GetImage() == VK_NULL_HANDLE,
            std::string(functionName) + ": source texture has no native image");

        const ResolvedTextureCopy layout = ResolveTextureCopy(*pSrcTexture, *pDstBuffer, desc, functionName);

        for (uint32_t layer = 0; layer < desc.LayerCount; ++layer)
        {
            const VkBufferImageCopy copyRegion = MakeBufferImageCopy(layout, desc, layer);
            vkCmdCopyImageToBuffer(
                m_CommandBuffer,
                pSrcTextureVulkan->GetImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                dstBuffer,
                1, &copyRegion);
        }

        if (pDstBuffer->GetMemoryType() == RHIMemoryHeapType::Readback)
        {
            RecordReadbackHostBarrier(m_CommandBuffer, dstBuffer, 0, VK_WHOLE_SIZE);
        }
    }

    void CommandListVulkan::CopyTextureToTexture(RHITexture* pDstTexture, RHITexture* pSrcTexture)
    {
        const char* functionName = "CommandListVulkan::CopyTextureToTexture";
        ThrowIf(pDstTexture == nullptr || pSrcTexture == nullptr,
            std::string(functionName) + ": texture is null");
        ValidateTextureUsage(*pDstTexture, TextureUsage::CopyDest, functionName);
        ValidateTextureUsage(*pSrcTexture, TextureUsage::CopySource, functionName);
        ValidateTextureCopyCompatibility(*pDstTexture, *pSrcTexture, functionName);

        TextureVulkan* pDstTextureVulkan = GetVulkanTexture(pDstTexture, functionName);
        TextureVulkan* pSrcTextureVulkan = GetVulkanTexture(pSrcTexture, functionName);
        ThrowIf(pDstTextureVulkan->GetImage() == VK_NULL_HANDLE || pSrcTextureVulkan->GetImage() == VK_NULL_HANDLE,
            std::string(functionName) + ": texture has no native image");

        const TextureDesc textureDesc = pDstTexture->GetDesc();
        const uint32_t mipLevels = NormalizeTextureCount(textureDesc.MipLevels);
        const uint32_t arrayLayers = NormalizeTextureCount(textureDesc.ArrayLayers);
        const uint32_t depth = NormalizeTextureCount(textureDesc.Depth);

        for (uint32_t mipLevel = 0; mipLevel < mipLevels; ++mipLevel)
        {
            VkImageCopy copyRegion{};
            copyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            copyRegion.srcSubresource.mipLevel = mipLevel;
            copyRegion.srcSubresource.baseArrayLayer = 0;
            copyRegion.srcSubresource.layerCount = arrayLayers;
            copyRegion.srcOffset = { 0, 0, 0 };

            copyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            copyRegion.dstSubresource.mipLevel = mipLevel;
            copyRegion.dstSubresource.baseArrayLayer = 0;
            copyRegion.dstSubresource.layerCount = arrayLayers;
            copyRegion.dstOffset = { 0, 0, 0 };

            copyRegion.extent = {
                GetMipDimension(textureDesc.Width, mipLevel),
                GetMipDimension(textureDesc.Height, mipLevel),
                GetMipDimension(depth, mipLevel)
            };

            // Assumes the caller has transitioned both textures to TRANSFER_SRC_OPTIMAL / TRANSFER_DST_OPTIMAL.
            vkCmdCopyImage(
                m_CommandBuffer,
                pSrcTextureVulkan->GetImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                pDstTextureVulkan->GetImage(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1, &copyRegion);
        }
    }

    void CommandListVulkan::CopyBufferRegion(RHIBuffer* pDstBuffer, uint64_t dstOffset, RHIBuffer* pSrcBuffer, uint64_t srcOffset, uint64_t numBytes)
    {
        const char* functionName = "CommandListVulkan::CopyBufferRegion";
        ThrowIf(pDstBuffer == nullptr || pSrcBuffer == nullptr, std::string(functionName) + ": buffer is null");
        ValidateBufferCopyHeapTypes(pDstBuffer, pSrcBuffer, functionName);
        ValidateBufferCopyRange(pDstBuffer, dstOffset, pSrcBuffer, srcOffset, numBytes, functionName);
        if (numBytes == 0)
        {
            return;
        }

        CopyBufferRangeVulkan(m_CommandBuffer, pDstBuffer, dstOffset, pSrcBuffer, srcOffset, numBytes, functionName);
    }
}