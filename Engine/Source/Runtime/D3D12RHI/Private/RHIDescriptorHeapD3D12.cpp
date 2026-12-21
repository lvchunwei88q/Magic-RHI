#include "RHIDescriptorHeapD3D12.h"

namespace RHI
{
    namespace
    {
        D3D12_DESCRIPTOR_HEAP_DESC MakeShaderVisibleHeapDesc(D3D12_DESCRIPTOR_HEAP_TYPE InType, UINT InCount)
        {
            D3D12_DESCRIPTOR_HEAP_DESC Desc{};
            Desc.Type = InType;
            Desc.NumDescriptors = InCount;
            Desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            Desc.NodeMask = 0;
            return Desc;
        }

        D3D12_FILTER ConvertFilter(SamplerFilter filter)
        {
            switch (filter)
            {
            case SamplerFilter::Point:
                return D3D12_FILTER_MIN_MAG_MIP_POINT;
            case SamplerFilter::Bilinear:
                return D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            case SamplerFilter::Trilinear:
                return D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            case SamplerFilter::Anisotropic:
                return D3D12_FILTER_ANISOTROPIC;
            default:
                return D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            }
        }

        D3D12_TEXTURE_ADDRESS_MODE ConvertAddressMode(SamplerAddressMode mode)
        {
            switch (mode)
            {
            case SamplerAddressMode::Wrap:
                return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            case SamplerAddressMode::Mirror:
                return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
            case SamplerAddressMode::Clamp:
                return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            case SamplerAddressMode::Border:
                return D3D12_TEXTURE_ADDRESS_MODE_BORDER;
            case SamplerAddressMode::MirrorOnce:
                return D3D12_TEXTURE_ADDRESS_MODE_MIRROR_ONCE;
            default:
                return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            }
        }

        D3D12_COMPARISON_FUNC ConvertComparisonFunc(RHICompareFunc func)
        {
            switch (func)
            {
            case RHICompareFunc::Never:
                return D3D12_COMPARISON_FUNC_NEVER;
            case RHICompareFunc::Less:
                return D3D12_COMPARISON_FUNC_LESS;
            case RHICompareFunc::Equal:
                return D3D12_COMPARISON_FUNC_EQUAL;
            case RHICompareFunc::LessEqual:
                return D3D12_COMPARISON_FUNC_LESS_EQUAL;
            case RHICompareFunc::Greater:
                return D3D12_COMPARISON_FUNC_GREATER;
            case RHICompareFunc::NotEqual:
                return D3D12_COMPARISON_FUNC_NOT_EQUAL;
            case RHICompareFunc::GreaterEqual:
                return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
            case RHICompareFunc::Always:
                return D3D12_COMPARISON_FUNC_ALWAYS;
            default:
                return D3D12_COMPARISON_FUNC_NEVER;
            }
        }
    }

    DescriptorHeapD3D12::DescriptorHeapD3D12(ID3D12Device* InDevice, const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIDescriptorHeap(InCreateInfo)
        , m_Device(InDevice)
    {
        ThrowIf(InDevice == nullptr, "DescriptorHeapD3D12 requires a valid ID3D12Device");

        constexpr uint32_t QuotaCount = static_cast<uint32_t>(RHIDescriptorQuotaType::Count);

        // Count the quota of each type (the base class guarantees each type appears only once).
        std::array<uint32_t, QuotaCount> Counts{};
        for (const DescriptorPoolSize& Size : GetPoolSizes())
        {
            const uint32_t TypeIndex = static_cast<uint32_t>(Size.Type);
            if (TypeIndex < QuotaCount)
            {
                Counts[TypeIndex] += Size.DescriptorCount;
            }
        }

        // Lay out regions in quota type order: Sampler goes to the sampler heap, all other types go to the resource heap in turn.
        UINT ResourceCount = 0;
        UINT SamplerCount = 0;
        for (uint32_t TypeIndex = 0; TypeIndex < QuotaCount; ++TypeIndex)
        {
            if (Counts[TypeIndex] == 0)
            {
                continue;
            }

            if (static_cast<RHIDescriptorQuotaType>(TypeIndex) == RHIDescriptorQuotaType::Sampler)
            {
                m_Regions[TypeIndex] = {DescriptorHeapTypeD3D12::SamplerHeap, SamplerCount, Counts[TypeIndex]};
                SamplerCount += Counts[TypeIndex];
            }
            else
            {
                // Sampled/storage images, texel buffers and uniform/storage
                // buffers all map to CBV/SRV/UAV descriptors in one heap.
                m_Regions[TypeIndex] = {DescriptorHeapTypeD3D12::ResourceHeap, ResourceCount, Counts[TypeIndex]};
                ResourceCount += Counts[TypeIndex];
            }
        }

        if (ResourceCount == 0 && SamplerCount == 0)
        {
            ThrowErrorMessage("DescriptorHeapD3D12: empty quota, at least one Resource (CBV/SRV/UAV) or Sampler entry is required");
        }

        if (ResourceCount > 0)
        {
            const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc =
                MakeShaderVisibleHeapDesc(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, ResourceCount);

            ThrowIfFailed(InDevice->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(&m_ResourceHeap)));

            m_ResourceDescriptorStride =
                InDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

            // Mark the resource heap type.
            m_HeapType |= DescriptorHeapTypeD3D12::ResourceHeap;
        }

        if (SamplerCount > 0)
        {
            const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc =
                MakeShaderVisibleHeapDesc(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, SamplerCount);

            ThrowIfFailed(InDevice->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(&m_SamplerHeap)));

            m_SamplerDescriptorStride =
                InDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

            // Mark the sampler heap type.
            m_HeapType |= DescriptorHeapTypeD3D12::SamplerHeap;
        }
    }

    DescriptorHeapD3D12::~DescriptorHeapD3D12() = default;

    DescriptorRegionD3D12 DescriptorHeapD3D12::GetRegion(RHIDescriptorQuotaType Type) const
    {
        const uint32_t TypeIndex = static_cast<uint32_t>(Type);
        if (TypeIndex >= static_cast<uint32_t>(RHIDescriptorQuotaType::Count))
        {
            return DescriptorRegionD3D12{};
        }
        return m_Regions[TypeIndex];
    }

    D3D12_CPU_DESCRIPTOR_HANDLE DescriptorHeapD3D12::GetCPUHandle(const RHIDescriptorSlot& Slot) const
    {
        ID3D12DescriptorHeap* Heap = nullptr;
        uint32_t HeapIndex = 0;
        UINT DescriptorStride = 0;
        if (!ResolveSlot(Slot, Heap, HeapIndex, DescriptorStride))
        {
            return D3D12_CPU_DESCRIPTOR_HANDLE{};
        }

        D3D12_CPU_DESCRIPTOR_HANDLE Handle = Heap->GetCPUDescriptorHandleForHeapStart();
        Handle.ptr += static_cast<SIZE_T>(HeapIndex) * DescriptorStride;
        return Handle;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE DescriptorHeapD3D12::GetGPUHandle(const RHIDescriptorSlot& Slot) const
    {
        ID3D12DescriptorHeap* Heap = nullptr;
        uint32_t HeapIndex = 0;
        UINT DescriptorStride = 0;
        if (!ResolveSlot(Slot, Heap, HeapIndex, DescriptorStride))
        {
            return D3D12_GPU_DESCRIPTOR_HANDLE{};
        }

        D3D12_GPU_DESCRIPTOR_HANDLE Handle = Heap->GetGPUDescriptorHandleForHeapStart();
        Handle.ptr += static_cast<UINT64>(HeapIndex) * DescriptorStride;
        return Handle;
    }

    bool DescriptorHeapD3D12::ResolveSlot(const RHIDescriptorSlot& Slot,
                                          ID3D12DescriptorHeap*& OutHeap,
                                          uint32_t& OutHeapIndex,
                                          UINT& OutDescriptorStride) const
    {
        OutHeap = nullptr;
        OutHeapIndex = 0;
        OutDescriptorStride = 0;

        if (!Slot.IsValid() || Slot.Heap != static_cast<const RHIDescriptorHeap*>(this))
        {
            return false;
        }

        const DescriptorRegionD3D12 Region = GetRegion(Slot.Type);
        if (!Region.IsValid() || Slot.Index >= Region.Count)
        {
            return false;
        }

        if (Region.HeapType == DescriptorHeapTypeD3D12::SamplerHeap)
        {
            OutHeap = m_SamplerHeap.Get();
            OutDescriptorStride = m_SamplerDescriptorStride;
        }
        else if (Region.HeapType == DescriptorHeapTypeD3D12::ResourceHeap)
        {
            OutHeap = m_ResourceHeap.Get();
            OutDescriptorStride = m_ResourceDescriptorStride;
        }

        if (OutHeap == nullptr)
        {
            return false;
        }

        OutHeapIndex = Region.Offset + Slot.Index;
        return true;
    }

    bool DescriptorHeapD3D12::CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc)
    {
        (void)Slot;
        (void)Desc;
        return false;
    }

    bool DescriptorHeapD3D12::CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc)
    {
        (void)Slot;
        (void)Desc;
        return false;
    }

    bool DescriptorHeapD3D12::CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc)
    {
        (void)Slot;
        (void)Desc;
        return false;
    }

    bool DescriptorHeapD3D12::CreateSampler(const RHIDescriptorSlot& Slot, const SamplerStateDesc& Desc)
    {
        if (m_Device == nullptr || !Slot.IsValid() || Slot.Heap != this || Slot.Type != RHIDescriptorQuotaType::Sampler)
        {
            return false;
        }

        const D3D12_CPU_DESCRIPTOR_HANDLE Handle = GetCPUHandle(Slot);
        if (Handle.ptr == 0)
        {
            return false;
        }

        ThrowIf(Desc.MaxAnisotropy < 1 || Desc.MaxAnisotropy > 16,
            "CreateSampler: MaxAnisotropy must be in [1, 16]");
        ThrowIf(Desc.MinLOD > Desc.MaxLOD,
            "CreateSampler: MinLOD must not exceed MaxLOD");

        D3D12_SAMPLER_DESC SamplerDesc{};
        SamplerDesc.Filter = ConvertFilter(Desc.Filter);
        SamplerDesc.AddressU = ConvertAddressMode(Desc.AddressU);
        SamplerDesc.AddressV = ConvertAddressMode(Desc.AddressV);
        SamplerDesc.AddressW = ConvertAddressMode(Desc.AddressW);
        SamplerDesc.MipLODBias = Desc.MipLODBias;
        SamplerDesc.MaxAnisotropy = Desc.MaxAnisotropy;
        SamplerDesc.ComparisonFunc = ConvertComparisonFunc(Desc.ComparisonFunc);
        SamplerDesc.BorderColor[0] = Desc.BorderColor[0];
        SamplerDesc.BorderColor[1] = Desc.BorderColor[1];
        SamplerDesc.BorderColor[2] = Desc.BorderColor[2];
        SamplerDesc.BorderColor[3] = Desc.BorderColor[3];
        SamplerDesc.MinLOD = Desc.MinLOD;
        SamplerDesc.MaxLOD = Desc.MaxLOD;

        m_Device->CreateSampler(&SamplerDesc, Handle);
        return true;
    }
}
