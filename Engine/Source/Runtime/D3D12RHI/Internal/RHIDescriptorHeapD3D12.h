#pragma once

#include <RHIResourceD3D12.h>
#include <RHIDescriptorHeap.h>

namespace RHI
{
    enum class DescriptorHeapTypeD3D12 : uint8_t
    {
        None            = 0,
        ResourceHeap    = 1 << 0, // CBV/SRV/UAV heap
        SamplerHeap     = 1 << 1,   // Sampler heap
        All = ResourceHeap | SamplerHeap
    };
    ENUM_CLASS_FLAGS(DescriptorHeapTypeD3D12);

    /**
     * @brief D3D12 descriptor heap.
     *
     * A single RHI quota pool is split into at most two shader-visible D3D12
     * heaps: CBV/SRV/UAV share one heap, while samplers require a separate
     * SAMPLER heap.
     */
    class DescriptorHeapD3D12 : public RHIDescriptorHeap
    {
    public:
        DescriptorHeapD3D12(ID3D12Device* InDevice, const DescriptorPoolCreateInfo& InCreateInfo);
        ~DescriptorHeapD3D12() override;

        DescriptorHeapTypeD3D12 GetDescriptorHeapTypeD3D12() const { return m_HeapType; }

        /** CBV/SRV/UAV heap (null when the pool has no such quota). */
        ID3D12DescriptorHeap* GetResourceHeap() const { return m_ResourceHeap.Get(); }

        /** Sampler heap (null when the pool has no sampler quota). */
        ID3D12DescriptorHeap* GetSamplerHeap() const { return m_SamplerHeap.Get(); }

        UINT GetResourceDescriptorSize() const { return m_ResourceDescriptorSize; }
        UINT GetSamplerDescriptorSize() const { return m_SamplerDescriptorSize; }

    private:
        ComPtr<ID3D12DescriptorHeap> m_ResourceHeap;
        ComPtr<ID3D12DescriptorHeap> m_SamplerHeap;

        UINT m_ResourceDescriptorSize = 0;
        UINT m_SamplerDescriptorSize = 0;

        DescriptorHeapTypeD3D12 m_HeapType = DescriptorHeapTypeD3D12::None;
    };
}
