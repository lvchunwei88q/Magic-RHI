#pragma once

#include "RHIResource.h"

#include <cstdint>

namespace RHI
{
    /**
     * @brief Per-descriptor quota category used when creating a descriptor heap/pool.
     *
     * The categories follow the Vulkan descriptor-type model; the D3D12 backend
     * maps them onto its CBV/SRV/UAV and sampler heap split.
     */
    enum class RHIDescriptorQuotaType : uint8_t
    {
        Sampler = 0,              // Sampler state: how a texture is filtered and addressed (not the texture itself)
        SampledImage,             // Texture sampled read-only by a shader (texture SRV)
        StorageImage,             // Texture readable and writable by a shader (texture UAV)
        UniformTexelBuffer,       // Read-only formatted buffer read with a pixel format (a buffer SRV variant)
        StorageTexelBuffer,       // Read-write formatted buffer (a buffer UAV variant)
        UniformBuffer,            // Constant buffer: small read-only data read by shaders, e.g. the MVP matrix (CBV)
        StorageBuffer,            // Storage buffer: large read-write structured data (buffer SRV/UAV)
        Count
    };

    /**
     * @brief Number of descriptors of one type in a descriptor pool.
     */
    struct DescriptorPoolSize
    {
        // Descriptor type. Must be set by the caller; Count is only an "uninitialized" sentinel.
        RHIDescriptorQuotaType Type = RHIDescriptorQuotaType::Count;

        // Number of descriptors of this type the pool can allocate.
        uint32_t DescriptorCount = 0;
    };

    /**
     * @brief Descriptor pool creation info.
     */
    struct DescriptorPoolCreateInfo
    {
        // Maximum number of descriptor sets that can be allocated.
        uint32_t MaxSets = 0;

        // Number of elements in the PoolSizes array (VkDescriptorPoolCreateInfo::poolSizeCount).
        uint32_t PoolSizeCount = 0;

        // Array of per-type capacities (VkDescriptorPoolCreateInfo::pPoolSizes).
        const DescriptorPoolSize* PoolSizes = nullptr;
    };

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
