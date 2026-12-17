#include "RHIMemoryPoolVulKan.h"

#include <Common/Checker.h>

namespace RHI
{
    namespace
    {
        // Fill the required/preferred Vulkan memory properties for an RHI memory domain.
        void FillMemoryTypeSelect(RHIMemoryHeapType InType, VmaAllocationCreateInfo& OutInfo)
        {
            OutInfo = VmaAllocationCreateInfo{};

            switch (InType)
            {
            case RHIMemoryHeapType::Upload:
                // CPU write-only upload memory: host visible and coherent.
                OutInfo.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT
                                      | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
                break;

            case RHIMemoryHeapType::Readback:
                // CPU readback memory: host visible/coherent, prefer cached reads.
                OutInfo.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT
                                      | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
                OutInfo.preferredFlags = VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
                break;

            case RHIMemoryHeapType::Default:
            default:
                // GPU-local video memory, not CPU accessible.
                OutInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
                break;
            }
        }
    }

    MemoryPoolVulKan::MemoryPoolVulKan(VmaAllocator InAllocator, const RHIPoolDesc& InDesc)
        : RHIMemoryPool(InDesc)
        , m_Allocator(InAllocator)
    {
        VmaAllocationCreateInfo typeSelect{};
        FillMemoryTypeSelect(InDesc.MemoryType, typeSelect);

        // A custom VmaPool is bound to one memory type, so resolve the index first.
        uint32_t memoryTypeIndex = 0;
        VkResult result = vmaFindMemoryTypeIndex(
            m_Allocator, UINT32_MAX, &typeSelect, &memoryTypeIndex);
        ThrowIf(result != VK_SUCCESS,
                "Failed to find a memory type for the Vulkan memory pool");

        VmaPoolCreateInfo poolInfo{};
        poolInfo.memoryTypeIndex = memoryTypeIndex;
        poolInfo.blockSize = static_cast<VkDeviceSize>(InDesc.BlockSize);
        poolInfo.minBlockCount = static_cast<size_t>(InDesc.MinBlockCount);
        // A MaxBlockCount of 0 means "no limit" in VMA.
        poolInfo.maxBlockCount = static_cast<size_t>(InDesc.MaxBlockCount);

        result = vmaCreatePool(m_Allocator, &poolInfo, &m_Pool);
        ThrowIf(result != VK_SUCCESS, "Failed to create the VMA pool");
    }

    MemoryPoolVulKan::~MemoryPoolVulKan()
    {
        if (m_Pool != VK_NULL_HANDLE)
        {
            // vmaDestroyPool must receive the same allocator used to create the pool.
            vmaDestroyPool(m_Allocator, m_Pool);
            m_Pool = VK_NULL_HANDLE;
        }
        // The allocator itself is owned by the shared context and must outlive this pool.
        m_Allocator = VK_NULL_HANDLE;
    }
}
