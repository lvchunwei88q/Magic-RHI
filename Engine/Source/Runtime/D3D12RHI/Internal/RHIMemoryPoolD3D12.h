#pragma once

#include <RHIMemoryPool.h>

namespace RHI
{
    /**
     * @brief D3D12 memory pool.
     *
     * D3D12 backend implementation of RHIMemoryPool.
     */
    class MemoryPoolD3D12 : public RHIMemoryPool
    {
    public:
        MemoryPoolD3D12();
        ~MemoryPoolD3D12() override;
    };
}
