#include "RHIMemoryPoolD3D12.h"

#include <Common/Checker.h>

namespace RHI
{
    namespace
    {
        // Map the common memory domain to a D3D12 heap type.
        D3D12_HEAP_TYPE ToD3D12HeapType(RHIMemoryHeapType InType)
        {
            switch (InType)
            {
            case RHIMemoryHeapType::Upload:
                return D3D12_HEAP_TYPE_UPLOAD;
            case RHIMemoryHeapType::Readback:
                return D3D12_HEAP_TYPE_READBACK;
            case RHIMemoryHeapType::Default:
            default:
                return D3D12_HEAP_TYPE_DEFAULT;
            }
        }
    }

    MemoryPoolD3D12::MemoryPoolD3D12(D3D12MA::Allocator* InAllocator, const RHIPoolDesc& InDesc)
        : RHIMemoryPool(InDesc)
        , m_Allocator(InAllocator)
    {
        D3D12MA::POOL_DESC poolDesc{};
        poolDesc.Flags = D3D12MA_RECOMMENDED_POOL_FLAGS;

        // For non-custom heap types only Type is required; the remaining heap
        // properties are inferred by the runtime.
        poolDesc.HeapProperties.Type = ToD3D12HeapType(InDesc.MemoryType);
        poolDesc.HeapProperties.CreationNodeMask = 1;
        poolDesc.HeapProperties.VisibleNodeMask = 1;

        // Generic pool for buffers and non-RTV/DSV textures. On Resource Heap
        // Tier 1 these categories cannot be mixed in one heap; RTV/DSV pools
        // must be created separately when needed.
        poolDesc.HeapFlags = D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES
                           | D3D12MA_RECOMMENDED_HEAP_FLAGS;

        poolDesc.BlockSize = InDesc.BlockSize;
        poolDesc.MinBlockCount = InDesc.MinBlockCount;
        // A MaxBlockCount of 0 means "no limit" in D3D12MA.
        poolDesc.MaxBlockCount = InDesc.MaxBlockCount;

        ThrowIfFailed(m_Allocator->CreatePool(&poolDesc, &m_Pool));
    }

    MemoryPoolD3D12::~MemoryPoolD3D12()
    {
        if (m_Pool != nullptr)
        {
            m_Pool->Release();
            m_Pool = nullptr;
        }
        // The allocator itself is owned by the shared context and must outlive this pool.
        m_Allocator = nullptr;
    }
}
