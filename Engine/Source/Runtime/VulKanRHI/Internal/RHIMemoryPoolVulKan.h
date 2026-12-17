#pragma once

#include <RHIMemoryPool.h>

namespace RHI
{
    /**
     * @brief Vulkan memory pool.
     *
     * Vulkan backend implementation of RHIMemoryPool.
     */
    class MemoryPoolVulKan : public RHIMemoryPool
    {
    public:
        MemoryPoolVulKan();
        ~MemoryPoolVulKan() override;
    };
}
