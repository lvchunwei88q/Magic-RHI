#pragma once

#include "ResourceD3D12.h"
#include <RHIDescriptorHeap.h>

#include <array>
#include <memory>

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
     * @brief Region occupied by one descriptor quota type in a D3D12 descriptor heap.
     */
    struct DescriptorRegionD3D12
    {
        // Native heap that owns this region: the resource heap (CBV/SRV/UAV) or the sampler heap.
        DescriptorHeapTypeD3D12 HeapType = DescriptorHeapTypeD3D12::None;

        // Offset in descriptors from the start of that heap.
        uint32_t Offset = 0;

        // Number of descriptors in this region (the type's quota).
        uint32_t Count = 0;

        // Whether this type has a valid region in the current descriptor heap.
        bool IsValid() const
        {
            return HeapType != DescriptorHeapTypeD3D12::None && Count > 0;
        }
    };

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

        UINT GetResourceDescriptorStride() const { return m_ResourceDescriptorStride; }
        UINT GetSamplerDescriptorStride() const { return m_SamplerDescriptorStride; }

        /**
         * @brief Get the region of one quota type in the current descriptor heap.
         *        Returns an invalid region when the type has no quota.
         */
        DescriptorRegionD3D12 GetRegion(RHIDescriptorQuotaType Type) const;

        /**
         * @brief Get the D3D12 CPU descriptor handle for a slot.
         *        Returns an empty handle when the slot is invalid, does not belong
         *        to this heap, or its index is out of range.
         */
        D3D12_CPU_DESCRIPTOR_HANDLE GetCPUHandle(const RHIDescriptorSlot& Slot) const;

        /**
         * @brief Get the D3D12 GPU descriptor handle for a slot.
         *        Returns an empty handle when the slot is invalid, does not belong
         *        to this heap, or its index is out of range.
         */
        D3D12_GPU_DESCRIPTOR_HANDLE GetGPUHandle(const RHIDescriptorSlot& Slot) const;

        // Returns template info for root signature creation from this heap; it only carries the physical capacity of each quota type.
        std::unique_ptr<RHIRootSignatureTemplateInfo> GetRootSignatureTemplateInfo() const override;

        bool CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc) override;
        bool CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc) override;
        bool CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc) override;
        bool CreateSampler(const RHIDescriptorSlot& Slot, const SamplerStateDesc& Desc) override;

    private:
        // Resolve a slot into its native heap, heap index and descriptor stride; returns false for an invalid slot.
        bool ResolveSlot(const RHIDescriptorSlot& Slot,
                         ID3D12DescriptorHeap*& OutHeap,
                         uint32_t& OutHeapIndex,
                         UINT& OutDescriptorStride) const;

        // Device pointer needed to create sampler descriptors.
        ID3D12Device* m_Device = nullptr;

        ComPtr<ID3D12DescriptorHeap> m_ResourceHeap;
        ComPtr<ID3D12DescriptorHeap> m_SamplerHeap;

        UINT m_ResourceDescriptorStride = 0;
        UINT m_SamplerDescriptorStride = 0;

        DescriptorHeapTypeD3D12 m_HeapType = DescriptorHeapTypeD3D12::None;

        // Region occupied by each quota type in its owning native heap.
        std::array<DescriptorRegionD3D12, static_cast<size_t>(RHIDescriptorQuotaType::Count)> m_Regions{};
    };
}
