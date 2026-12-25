#pragma once

#include <RHIMemoryPool.h>
#include <D3D12MemAlloc.h>

namespace RHI
{
    /**
     * @brief D3D12 memory pool backed by a D3D12MA custom pool.
     *
     * The allocator is owned by D3D12LoaclSharedContext; this object only borrows it
     * and is responsible for releasing the pool it creates.
     */
    class MemoryPoolD3D12 : public RHIMemoryPool
    {
    public:
        MemoryPoolD3D12(D3D12MA::Allocator* InAllocator, const RHIPoolDesc& InDesc);
        ~MemoryPoolD3D12() override;

        D3D12MA::Pool* GetPool() const { return m_Pool; }

    private:
        // Borrowed allocator; not owned here and must outlive this pool.
        D3D12MA::Allocator* m_Allocator = nullptr;
        D3D12MA::Pool*      m_Pool      = nullptr;
    };
}
