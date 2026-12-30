#include "CommandListVulkan.h"
#include "DescriptorHeapVulkan.h"

namespace RHI
{
    void CommandListVulkan::SetDescriptorHeap(RHIDescriptorHeap* /*pDescriptorHeap*/)
    {
        // TODO: Bind the VkDescriptorSet owned by the descriptor heap to set 0.
    }
}