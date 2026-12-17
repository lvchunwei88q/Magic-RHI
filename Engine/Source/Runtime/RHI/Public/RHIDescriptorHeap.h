#pragma once

#include "RHIResource.h"

namespace RHI
{
    /**
     * @brief Descriptor heap / pool.
     *
     * Backend-neutral quota bookkeeping. The concrete native object
     * (D3D12 descriptor heaps / a Vulkan descriptor pool) is created by the
     * backend subclasses.
     */
    class RHI_API RHIDescriptorHeap : public RHIResource
    {
    public:
        RHIDescriptorHeap();

        /**
         * @brief Build the pool capacity from a creation descriptor.
         *        The per-type sizes are copied so the heap owns its quota table.
         */
        explicit RHIDescriptorHeap(const DescriptorPoolCreateInfo& InCreateInfo);

        virtual ~RHIDescriptorHeap() = default;

        /** Maximum number of descriptor sets allocatable from this pool. */
        uint32_t GetMaxSets() const { return MaxSets; }

        /** Number of per-type DescriptorPoolSize entries. */
        uint32_t GetPoolSizeCount() const { return static_cast<uint32_t>(PoolSizes.size()); }

        /** Per-type descriptor quotas. */
        const std::vector<DescriptorPoolSize>& GetPoolSizes() const { return PoolSizes; }

        /**
         * @brief Total number of descriptors across all quota types.
         *        This is the sum of DescriptorPoolSize::DescriptorCount; it is
         *        independent of MaxSets, which limits descriptor-set count.
         */
        uint32_t GetTotalDescriptorCount() const;

        /** Remaining quotas, one entry per type, in the same order as GetPoolSizes(). */
        const std::vector<DescriptorPoolSize>& GetRemainingPoolSizes() const
        {
            return RemainingPoolSizes;
        }

        /**
         * @brief Get the remaining capacity of one descriptor type.
         *        Returns count 0 when the type has no quota in this pool.
         */
        DescriptorPoolSize GetRemainingPoolSize(RHIDescriptorQuotaType Type) const;

        /**
         * @brief Update the remaining capacity of one descriptor type.
         * @param Type   Descriptor quota type.
         * @param Delta  Negative consumes descriptors (allocation), positive
         *               restores them (free). Restoration is clamped to the total
         *               quota; consumption that would go below zero is rejected
         *               without changing the state.
         * @return true if the type exists and the update was applied.
         */
        bool UpdateRemainingCapacity(RHIDescriptorQuotaType Type, int64_t Delta);

    protected:
        // Maximum number of descriptor sets (VkDescriptorPoolCreateInfo::maxSets).
        uint32_t MaxSets = 0;

        // Owned per-type quotas (VkDescriptorPoolCreateInfo::pPoolSizes).
        std::vector<DescriptorPoolSize> PoolSizes;

        // Remaining allocatable descriptors per type, initialized from PoolSizes.
        std::vector<DescriptorPoolSize> RemainingPoolSizes;
    };
}
