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
    }

    DescriptorHeapD3D12::DescriptorHeapD3D12(ID3D12Device* InDevice, const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIDescriptorHeap(InCreateInfo)
    {
        ThrowIf(InDevice == nullptr, "DescriptorHeapD3D12 requires a valid ID3D12Device");

        UINT ResourceCount = 0;
        UINT SamplerCount = 0;

        for (const DescriptorPoolSize& Size : GetPoolSizes())
        {
            if (Size.Type == RHIDescriptorQuotaType::Sampler)
            {
                SamplerCount += Size.DescriptorCount;
            }
            else if (Size.Type != RHIDescriptorQuotaType::Count)
            {
                // Sampled/storage images, texel buffers and uniform/storage
                // buffers all map to CBV/SRV/UAV descriptors in one heap.
                ResourceCount += Size.DescriptorCount;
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

            m_ResourceDescriptorSize =
                InDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

            // Mark the resource heap type.
            m_HeapType |= DescriptorHeapTypeD3D12::ResourceHeap;
        }

        if (SamplerCount > 0)
        {
            const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc =
                MakeShaderVisibleHeapDesc(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, SamplerCount);

            ThrowIfFailed(InDevice->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(&m_SamplerHeap)));

            m_SamplerDescriptorSize =
                InDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

            // Mark the sampler heap type.
            m_HeapType |= DescriptorHeapTypeD3D12::SamplerHeap;
        }
    }

    DescriptorHeapD3D12::~DescriptorHeapD3D12() = default;
}
