#pragma once

#include <RHIMemoryPool.h>
#include <vk_mem_alloc.h>

namespace RHI
{
    /**
     * @brief Vulkan memory pool backed by a VmaPool.
     *
     * The allocator is owned by VulkanLoaclSharedContext; this object only borrows it
     * and is responsible for destroying the pool it creates.
     */
    class MemoryPoolVulkan : public RHIMemoryPool
    {
    public:
        MemoryPoolVulkan(VmaAllocator InAllocator, const RHIPoolDesc& InDesc);
        ~MemoryPoolVulkan() override;

        VmaPool GetPool() const { return m_Pool; }

    private:
        // Borrowed allocator; required by vmaDestroyPool when the pool is destroyed.
        VmaAllocator m_Allocator = VK_NULL_HANDLE;
        VmaPool      m_Pool      = VK_NULL_HANDLE;
    };
}
