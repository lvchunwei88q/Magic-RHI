#include <Common/Checker.h>
#include "RHIResourceVulKan.h"

namespace RHI
{
    // =====================================================================
    // BufferVulKan

    BufferVulKan::~BufferVulKan()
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

    void* BufferVulKan::Map()
    {
        if (GetMemoryType() != RHIMemoryHeapType::Default)
        {
            VkResult result = vmaMapMemory(m_Allocator, m_Allocation, &m_MappedData);
            if (result != VK_SUCCESS)
            {
                m_MappedData = nullptr;
                ThrowErrorMessage("BufferVulKan: Failed to map buffer memory");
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
                    ThrowErrorMessage("BufferVulKan: Failed to invalidate readback memory");
                    return nullptr;
                }
            }
            return m_MappedData;
        }

        ThrowErrorMessage("BufferVulKan: Cannot map default buffer");
        return nullptr;
    }

    void BufferVulKan::Unmap()
    {
        if (m_MappedData && GetMemoryType() != RHIMemoryHeapType::Default)
        {
            vmaUnmapMemory(m_Allocator, m_Allocation);
            m_MappedData = nullptr;
        }
    }

    uint64_t BufferVulKan::GetGPUVirtualAddress() const
    {
        return 0;
    }

    // =====================================================================
    // TextureVulKan

    TextureVulKan::~TextureVulKan()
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

    uint64_t TextureVulKan::GetSize() const
    {
        return GetTextureSizeInBytes(GetDesc());
    }

    // =====================================================================
    // Views

    RenderTargetViewVulKan::~RenderTargetViewVulKan()
    {
        vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
    }

    DepthStencilViewVulKan::~DepthStencilViewVulKan()
    {
        vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
    }
}