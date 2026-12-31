#include "RHIDescriptorHeap.h"

#include <CoreMinimal.h>

namespace RHI
{
    // ====================================================================
    // RHIDescriptorHeap
    // ====================================================================

    RHIDescriptorHeap::RHIDescriptorHeap()
        : RHIResource(RRT_None)
    {
    }

    RHIDescriptorHeap::RHIDescriptorHeap(const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIResource(RRT_None)
    {
        // Each descriptor type may appear only once in the quota table; duplicates are rejected.
        uint64_t ResourceDescriptorCount = 0;
        if (InCreateInfo.PoolSizes != nullptr && InCreateInfo.PoolSizeCount > 0)
        {
            PoolSizes.reserve(InCreateInfo.PoolSizeCount);
            for (uint32_t i = 0; i < InCreateInfo.PoolSizeCount; ++i)
            {
                const DescriptorPoolSize& Size = InCreateInfo.PoolSizes[i];
                const uint32_t TypeIndex = static_cast<uint32_t>(Size.Type);
                if (TypeIndex >= QuotaTypeCount)
                {
                    continue;
                }

                // Validate the RHI hard limits before expanding FreeSlots, so an oversized
                // quota cannot trigger a large common-layer allocation first.
                if (Size.Type == RHIDescriptorQuotaType::Sampler)
                {
                    ThrowIf(Size.DescriptorCount > MaxSamplerDescriptorCount,
                            "DescriptorHeap: sampler descriptor quota exceeds RHI limit of 2048");
                }
                else
                {
                    ResourceDescriptorCount += static_cast<uint64_t>(Size.DescriptorCount);
                    ThrowIf(ResourceDescriptorCount > MaxResourceDescriptorCount,
                            "DescriptorHeap: resource descriptor quota exceeds RHI limit of 1000000");
                }

                for (const DescriptorPoolSize& Existing : PoolSizes)
                {
                    ThrowIf(Existing.Type == Size.Type,
                            "DescriptorHeap: duplicate descriptor quota type in PoolSizes");
                }

                PoolSizes.push_back(Size);
            }
        }

        RemainingPoolSizes = PoolSizes;

        // Initialize the free slot list of each type. Indices are pushed in descending
        // order so popping from the back yields ascending indices on allocation.
        for (const DescriptorPoolSize& PoolSize : PoolSizes)
        {
            const uint32_t TypeIndex = static_cast<uint32_t>(PoolSize.Type);
            std::vector<uint32_t>& Free = FreeSlots[TypeIndex];
            Free.reserve(PoolSize.DescriptorCount);
            for (uint32_t Index = PoolSize.DescriptorCount; Index > 0; --Index)
            {
                Free.push_back(Index - 1);
            }
        }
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

    RHIDescriptorSlot RHIDescriptorHeap::AllocateSlot(RHIDescriptorQuotaType Type)
    {
        const uint32_t TypeIndex = static_cast<uint32_t>(Type);
        if (TypeIndex >= QuotaTypeCount)
        {
            return RHIDescriptorSlot{};
        }

        std::vector<uint32_t>& Free = FreeSlots[TypeIndex];
        if (Free.empty())
        {
            // The quota of this type is exhausted.
            return RHIDescriptorSlot{};
        }

        const uint32_t Index = Free.back();
        Free.pop_back();
        UpdateRemainingCapacity(Type, -1);

        RHIDescriptorSlot Slot;
        Slot.Heap = this;
        Slot.Type = Type;
        Slot.Index = Index;
        return Slot;
    }

    bool RHIDescriptorHeap::FreeSlot(const RHIDescriptorSlot& Slot)
    {
        if (!Slot.IsValid() || Slot.Heap != this)
        {
            return false;
        }

        const uint32_t TypeIndex = static_cast<uint32_t>(Slot.Type);
        if (TypeIndex >= QuotaTypeCount)
        {
            return false;
        }

        // Look up the quota capacity of this type and validate the index range.
        uint32_t Capacity = 0;
        bool bFound = false;
        for (const DescriptorPoolSize& PoolSize : PoolSizes)
        {
            if (PoolSize.Type == Slot.Type)
            {
                Capacity = PoolSize.DescriptorCount;
                bFound = true;
                break;
            }
        }

        if (!bFound || Slot.Index >= Capacity)
        {
            return false;
        }

        std::vector<uint32_t>& Free = FreeSlots[TypeIndex];

        // Reject double free of the same slot.
        for (uint32_t FreeIndex : Free)
        {
            if (FreeIndex == Slot.Index)
            {
                return false;
            }
        }

        Free.push_back(Slot.Index);
        UpdateRemainingCapacity(Slot.Type, 1);
        return true;
    }
}
