#include <CoreMinimal.h>
#include "CommandListD3D12.h"
#include "StateConversionD3D12.h"

namespace RHI
{
    namespace
    {
        D3D12_RESOURCE_BARRIER_FLAGS ConvertResourceBarrierFlags(ResourceBarrierFlags flags)
        {
            D3D12_RESOURCE_BARRIER_FLAGS d3d12Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
            
            if ((flags & ResourceBarrierFlags::BeginOnly) != ResourceBarrierFlags::None)
                d3d12Flags |= D3D12_RESOURCE_BARRIER_FLAG_BEGIN_ONLY;
            
            if ((flags & ResourceBarrierFlags::EndOnly) != ResourceBarrierFlags::None)
                d3d12Flags |= D3D12_RESOURCE_BARRIER_FLAG_END_ONLY;
            
            return d3d12Flags;
        }

        ID3D12Resource* GetD3D12Resource(RHIResource* pResource, BarrierResourceType type)
        {
            switch(type){
                case BarrierResourceType::Texture:
                {
                    return SafeCast<TextureD3D12>(pResource)->GetResource();
                }
                case BarrierResourceType::Buffer:
                {
                    ThrowIf(pResource == nullptr || pResource->GetType() != RRT_Buffer,
                        "ResourceBarrier: resource is not a buffer");
                    ID3D12Resource* pBufferResource = GetD3D12BufferResource(static_cast<RHIBuffer*>(pResource));
                    ThrowIf(pBufferResource == nullptr, "ResourceBarrier: buffer is not a D3D12 buffer");
                    return pBufferResource;
                }
                default:
                {
                    ThrowErrorMessage("Invalid resource type for resource barrier");
                    return nullptr;
                }
            }
        }
    }

    void CommandListD3D12::ResourceBarrier(uint32_t numBarriers, const BarrierDesc* pBarriers)
    {
        if (numBarriers == 0 || pBarriers == nullptr)
            return;

        // Same contract as the Vulkan backend: a rendering scope has to be closed before its
        // attachments are transitioned. D3D12 would tolerate the barrier, but tolerating it here
        // and rejecting it there would let a program run on one backend only.
        ThrowIf(m_InProgressRendering,
            "ResourceBarrier cannot be recorded inside a rendering scope; call EndRendering first");
        
        // Convert RHI barrier description to D3D12 barrier
        std::vector<D3D12_RESOURCE_BARRIER> d3d12Barriers;
        d3d12Barriers.reserve(numBarriers);
        
        for (uint32_t i = 0; i < numBarriers; ++i)
        {
            const auto& rhiBarrier = pBarriers[i];
            D3D12_RESOURCE_BARRIER d3d12Barrier = {};
            
            switch (rhiBarrier.Type)
            {
            case ResourceBarrierType::Transition:
            {
                d3d12Barrier.Type                       = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                d3d12Barrier.Flags                      = ConvertResourceBarrierFlags(rhiBarrier.Flags);
                
                // Get D3D12 resource pointer
                d3d12Barrier.Transition.pResource       = GetD3D12Resource(rhiBarrier.Transition.pResource, rhiBarrier.ResourceType);
                d3d12Barrier.Transition.Subresource     = rhiBarrier.Transition.Subresource;
                d3d12Barrier.Transition.StateBefore     = ConvertToD3D12State(rhiBarrier.Transition.StateBefore);
                d3d12Barrier.Transition.StateAfter      = ConvertToD3D12State(rhiBarrier.Transition.StateAfter);
                break;
            }
            case ResourceBarrierType::Aliasing:
            {
                d3d12Barrier.Type                       = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
                d3d12Barrier.Flags                      = D3D12_RESOURCE_BARRIER_FLAG_NONE;
                
                d3d12Barrier.Aliasing.pResourceBefore   = GetD3D12Resource(rhiBarrier.Aliasing.pResourceBefore, rhiBarrier.ResourceType);
                d3d12Barrier.Aliasing.pResourceAfter    = GetD3D12Resource(rhiBarrier.Aliasing.pResourceAfter, rhiBarrier.ResourceType);
                break;
            }
            case ResourceBarrierType::UAV:
            {
                d3d12Barrier.Type                       = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                d3d12Barrier.Flags                      = D3D12_RESOURCE_BARRIER_FLAG_NONE;
                
                d3d12Barrier.UAV.pResource              = GetD3D12Resource(rhiBarrier.UAV.pResource, rhiBarrier.ResourceType);
                break;
            }
            default:
#if RHI_ENABLE_RESOURCE_INFO
                ThrowErrorMessage("Unknown barrier type");
#endif
                Core::ErrorCapture::Capture("Unknown barrier type");
                continue;
            }
            
            d3d12Barriers.push_back(d3d12Barrier);
        }
        
        // Calling the ResourceBarrier of a D3D12 command list
        if (!d3d12Barriers.empty())
        {
            m_pCommandList->ResourceBarrier(
                static_cast<UINT>(d3d12Barriers.size()),
                d3d12Barriers.data()
            );
        }
    }
}
