#include "RHIMemoryPool.h"

namespace RHI
{
    RHIMemoryPool::RHIMemoryPool(const RHIPoolDesc& InDesc)
        : RHIResource(RRT_None)
        , m_MemoryType(InDesc.MemoryType)
        , m_BlockSize(InDesc.BlockSize)
    {
    }

    RHIMemoryPool::~RHIMemoryPool() = default;
}
