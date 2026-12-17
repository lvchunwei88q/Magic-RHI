#include "RHIResource.h"
#include <CoreMinimal.h>

namespace RHI
{
#if RHI_ENABLE_DEBUG_INFO
#endif

    // ====================================================================
    // RHIDescriptorHeap
    // ====================================================================

    RHIDescriptorHeap::RHIDescriptorHeap()
        : RHIResource(RRT_None)
    {
    }

    RHIDescriptorHeap::RHIDescriptorHeap(const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIResource(RRT_None)
        , MaxSets(InCreateInfo.MaxSets)
    {
        if (InCreateInfo.PoolSizes != nullptr && InCreateInfo.PoolSizeCount > 0)
        {
            PoolSizes.assign(
                InCreateInfo.PoolSizes,
                InCreateInfo.PoolSizes + InCreateInfo.PoolSizeCount);
        }

        RemainingPoolSizes = PoolSizes;
    }

    uint32_t RHIDescriptorHeap::GetTotalDescriptorCount() const
    {
        uint64_t Total = 0;
        for (const DescriptorPoolSize& PoolSize : PoolSizes)
        {
            Total += PoolSize.DescriptorCount;
        }
        return static_cast<uint32_t>(Total);
    }

    DescriptorPoolSize RHIDescriptorHeap::GetRemainingPoolSize(RHIDescriptorQuotaType Type) const
    {
        for (const DescriptorPoolSize& Remaining : RemainingPoolSizes)
        {
            if (Remaining.Type == Type)
            {
                return Remaining;
            }
        }

        Core::WarningCapture::Capture("Descriptor type not found in this pool");
        DescriptorPoolSize Empty;
        Empty.Type = Type;
        Empty.DescriptorCount = 0;
        return Empty;
    }

    bool RHIDescriptorHeap::UpdateRemainingCapacity(RHIDescriptorQuotaType Type, int64_t Delta)
    {
        for (size_t Index = 0; Index < RemainingPoolSizes.size(); ++Index)
        {
            DescriptorPoolSize& Remaining = RemainingPoolSizes[Index];
            if (Remaining.Type != Type)
            {
                continue;
            }

            const int64_t Next = static_cast<int64_t>(Remaining.DescriptorCount) + Delta;
            if (Next < 0)
            {
                // Not enough remaining capacity; keep the previous value.
                return false;
            }

            const int64_t MaxCount = static_cast<int64_t>(PoolSizes[Index].DescriptorCount);
            Remaining.DescriptorCount = static_cast<uint32_t>(Next > MaxCount ? MaxCount : Next);
            return true;
        }

        // The type is not part of this pool's quota table.
        return false;
    }
}
