#include <Common/Checker.h>
#include "RHIResourceVulkan.h"

namespace RHI
{
    // =====================================================================
    // BufferVulkan

    BufferVulkan::~BufferVulkan()
    {
        if (m_MappedData)
        {
            Unmap();
        }

        // vmaDestroyBuffer destroys the buffer and releases its allocation in one call.
        if (m_Buffer != VK_NULL_HANDLE)
        {
            vmaDestroyBuffer(m_Allocator, m_Buffer, m_Allocation);
            m_Buffer = VK_NULL_HANDLE;
            m_Allocation = VK_NULL_HANDLE;
        }
    }

    void* BufferVulkan::Map()
    {
        if (GetMemoryType() != RHIMemoryHeapType::Default)
        {
            VkResult result = vmaMapMemory(m_Allocator, m_Allocation, &m_MappedData);
            if (result != VK_SUCCESS)
            {
                m_MappedData = nullptr;
                ThrowErrorMessage("BufferVulkan: Failed to map buffer memory");
                return nullptr;
            }
            if (GetMemoryType() == RHIMemoryHeapType::Readback)
            {
                // Let VMA align the range to nonCoherentAtomSize and clamp it to the underlying
                // memory block; a raw sub-allocation range is neither atom-aligned nor reaches the
                // end of the VkDeviceMemory, which the validation layers reject.
                VkResult invalidateResult = vmaInvalidateAllocation(m_Allocator, m_Allocation, 0, VK_WHOLE_SIZE);
                if (invalidateResult != VK_SUCCESS)
                {
                    Unmap();
                    ThrowErrorMessage("BufferVulkan: Failed to invalidate readback memory");
                    return nullptr;
                }
            }
            return m_MappedData;
        }

        ThrowErrorMessage("BufferVulkan: Cannot map default buffer");
        return nullptr;
    }

    void BufferVulkan::Unmap()
    {
        if (m_MappedData && GetMemoryType() != RHIMemoryHeapType::Default)
        {
            vmaUnmapMemory(m_Allocator, m_Allocation);
            m_MappedData = nullptr;
        }
    }

    uint64_t BufferVulkan::GetGPUVirtualAddress() const
    {
        return 0;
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