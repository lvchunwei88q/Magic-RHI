#include "CommandListD3D12.h"
#include "DescriptorHeapD3D12.h"

namespace RHI
{
    void CommandListD3D12::SetDescriptorHeap(RHIDescriptorHeap* /*pDescriptorHeap*/)
    {
        // TODO: Bind the D3D12 resource heap and sampler heap owned by the descriptor heap.
    }
}