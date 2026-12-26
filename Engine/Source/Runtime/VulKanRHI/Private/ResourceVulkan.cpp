#include <Common/Checker.h>
#include "ResourceVulkan.h"

namespace RHI
{
    namespace
    {
        uint64_t ResolveBufferMapSize(const RHIBuffer& Buffer, uint64_t Offset, uint64_t Size)
        {
            const uint64_t BufferSize = Buffer.GetSize();
            ThrowIf(Offset > BufferSize, "Buffer map offset is outside the buffer");
            const uint64_t RemainingBytes = BufferSize - Offset;
            const uint64_t MapSize = Size == 0 ? RemainingBytes : Size;
            ThrowIf(MapSize > RemainingBytes, "Buffer map range is outside the buffer");
            return MapSize;
        }

        void DestroyBufferVulkan(VmaAllocator Allocator, VkBuffer& Buffer, VmaAllocation& Allocation)
        {
            // vmaDestroyBuffer destroys the buffer and releases its allocation in one call.
            if (Buffer != VK_NULL_HANDLE)
            {
                vmaDestroyBuffer(Allocator, Buffer, Allocation);
                Buffer = VK_NULL_HANDLE;
                Allocation = VK_NULL_HANDLE;
            }
        }
    }

    // =====================================================================
    // Buffer

    DefaultBufferVulkan::~DefaultBufferVulkan()
    {
        DestroyBufferVulkan(m_Allocator, m_Buffer, m_Allocation);
    }

    UploadBufferVulkan::~UploadBufferVulkan()
    {
        if (m_MappedData != nullptr)
        {
            vmaUnmapMemory(m_Allocator, m_Allocation);
            m_MappedData = nullptr;
        }
        DestroyBufferVulkan(m_Allocator, m_Buffer, m_Allocation);
    }

    void* UploadBufferVulkan::MapWrite(uint64_t offset, uint64_t size)
    {
        ResolveBufferMapSize(*this, offset, size);

        if (m_MappedData == nullptr)
        {
            const VkResult result = vmaMapMemory(m_Allocator, m_Allocation, &m_MappedData);
            if (result != VK_SUCCESS)
            {
                m_MappedData = nullptr;
                ThrowErrorMessage("UploadBufferVulkan: Failed to map buffer memory");
                return nullptr;
            }
        }
        return static_cast<uint8_t*>(m_MappedData) + offset;
    }

    void UploadBufferVulkan::UnmapWrite(uint64_t offset, uint64_t size)
    {
        if (m_MappedData == nullptr)
        {
            return;
        }

        const uint64_t mapSize = ResolveBufferMapSize(*this, offset, size);
        const VkResult flushResult = vmaFlushAllocation(m_Allocator, m_Allocation,
            static_cast<VkDeviceSize>(offset), static_cast<VkDeviceSize>(mapSize));
        vmaUnmapMemory(m_Allocator, m_Allocation);
        m_MappedData = nullptr;
        if (flushResult != VK_SUCCESS)
        {
            ThrowErrorMessage("UploadBufferVulkan: Failed to flush upload buffer memory");
        }
    }

    ReadbackBufferVulkan::~ReadbackBufferVulkan()
    {
        if (m_MappedData != nullptr)
        {
            vmaUnmapMemory(m_Allocator, m_Allocation);
            m_MappedData = nullptr;
        }
        DestroyBufferVulkan(m_Allocator, m_Buffer, m_Allocation);
    }

    const void* ReadbackBufferVulkan::MapRead(uint64_t offset, uint64_t size)
    {
        const uint64_t mapSize = ResolveBufferMapSize(*this, offset, size);

        if (m_MappedData == nullptr)
        {
            const VkResult result = vmaMapMemory(m_Allocator, m_Allocation, &m_MappedData);
            if (result != VK_SUCCESS)
            {
                m_MappedData = nullptr;
                ThrowErrorMessage("ReadbackBufferVulkan: Failed to map buffer memory");
                return nullptr;
            }
        }

        // Let VMA align the range to nonCoherentAtomSize and clamp it to the underlying
        // memory block; a raw sub-allocation range is neither atom-aligned nor reaches the
        // end of the VkDeviceMemory, which the validation layers reject.
        const VkResult invalidateResult = vmaInvalidateAllocation(m_Allocator, m_Allocation,
            static_cast<VkDeviceSize>(offset), static_cast<VkDeviceSize>(mapSize));
        if (invalidateResult != VK_SUCCESS)
        {
            vmaUnmapMemory(m_Allocator, m_Allocation);
            m_MappedData = nullptr;
            ThrowErrorMessage("ReadbackBufferVulkan: Failed to invalidate readback memory");
            return nullptr;
        }
        return static_cast<const uint8_t*>(m_MappedData) + offset;
    }

    void ReadbackBufferVulkan::UnmapRead(uint64_t offset, uint64_t size)
    {
        (void)offset;
        (void)size;
        if (m_MappedData != nullptr)
        {
            vmaUnmapMemory(m_Allocator, m_Allocation);
            m_MappedData = nullptr;
        }
    }

    // Resolve the native handle of any typed Vulkan buffer.
    VkBuffer GetVulkanBufferHandle(const RHIBuffer* Buffer)
    {
        if (Buffer == nullptr)
        {
            return VK_NULL_HANDLE;
        }

        switch (Buffer->GetMemoryType())
        {
        case RHIMemoryHeapType::Default:
            if (const auto* VulkanBuffer = dynamic_cast<const DefaultBufferVulkan*>(Buffer))
            {
                return VulkanBuffer->GetBuffer();
            }
            break;
        case RHIMemoryHeapType::Upload:
            if (const auto* VulkanBuffer = dynamic_cast<const UploadBufferVulkan*>(Buffer))
            {
                return VulkanBuffer->GetBuffer();
            }
            break;
        case RHIMemoryHeapType::Readback:
            if (const auto* VulkanBuffer = dynamic_cast<const ReadbackBufferVulkan*>(Buffer))
            {
                return VulkanBuffer->GetBuffer();
            }
            break;
        }
        return VK_NULL_HANDLE;
    }

    // =====================================================================
    // TextureVulkan

    TextureVulkan::~TextureVulkan()
    {
        // Owned images are released together with their VMA allocation. Externally owned images
        // (m_Allocation == VK_NULL_HANDLE, e.g. swap-chain images) are only destroyed when the
        // config explicitly allows it and never free memory VMA does not own.
        if (m_Config.DeconstructingDestructionImages && m_Image != VK_NULL_HANDLE)
        {
            if (m_Allocation != VK_NULL_HANDLE)
            {
                vmaDestroyImage(m_Allocator, m_Image, m_Allocation);
                m_Allocation = VK_NULL_HANDLE;
            }
            else
            {
                vkDestroyImage(GetDevice(), m_Image, nullptr);
            }
            m_Image = VK_NULL_HANDLE;
        }
    }

    uint64_t TextureVulkan::GetSize() const
    {
        return GetTextureSizeInBytes(GetDesc());
    }

    // =====================================================================
    // Views

    RenderTargetViewVulkan::~RenderTargetViewVulkan()
    {
        vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
    }

    DepthStencilViewVulkan::~DepthStencilViewVulkan()
    {
        vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
    }
}