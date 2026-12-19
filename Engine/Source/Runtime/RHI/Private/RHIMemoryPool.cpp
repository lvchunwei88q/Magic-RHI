#include "RHIMemoryPool.h"

namespace RHI
{
    RHIMemoryPool::RHIMemoryPool(const RHIPoolDesc& InDesc)
        : RHIResource(RRT_None), m_MemoryType(InDesc.MemoryType)
    {
    }

    RHIMemoryPool::~RHIMemoryPool() = default;
}
