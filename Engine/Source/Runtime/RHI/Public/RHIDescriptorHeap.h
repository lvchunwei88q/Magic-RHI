#pragma once

#include "RHIResource.h"
#include "RHIDescriptorView.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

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

    // RHI-wide hard limits for descriptor capacity: non-sampler resource descriptors
    // total at most 1,000,000, and samplers at most 2048. These limits match D3D12
    // shader-visible descriptor heap capacity limits and apply across backends.
    inline constexpr uint32_t MaxResourceDescriptorCount = 1'000'000u;
    inline constexpr uint32_t MaxSamplerDescriptorCount = 2'048u;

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
        // Number of elements in the PoolSizes array (VkDescriptorPoolCreateInfo::poolSizeCount).
        uint32_t PoolSizeCount = 0;

        // Array of per-type capacities (VkDescriptorPoolCreateInfo::pPoolSizes).
        const DescriptorPoolSize* PoolSizes = nullptr;
    };

    class RHIDescriptorHeap;
    class RHIRootSignatureTemplateInfo;

    /**
     * @brief Descriptor slot: a concrete position within one descriptor type array of a descriptor heap.
     *
     * The common layer consistently interprets Index as the index within its type:
     * - Vulkan: Type maps to a binding, Index maps to the array element dstArrayElement;
     * - D3D12: Type selects the resource heap or sampler heap, and the backend adds the
     *   type's region offset to Index to compute the handle.
     */
    struct RHIDescriptorSlot
    {
        // Descriptor heap that owns this slot.
        RHIDescriptorHeap* Heap = nullptr;

        // Descriptor type of this slot.
        RHIDescriptorQuotaType Type = RHIDescriptorQuotaType::Count;

        // Index within the array of this type
        uint32_t Index = 0;

        bool IsValid() const
        {
            return Heap != nullptr && Type != RHIDescriptorQuotaType::Count;
        }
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

        /** Number of per-type DescriptorPoolSize entries. */
        uint32_t GetPoolSizeCount() const { return static_cast<uint32_t>(PoolSizes.size()); }

        /** Per-type descriptor quotas. */
        const std::vector<DescriptorPoolSize>& GetPoolSizes() const { return PoolSizes; }

        // Returns descriptor heap template info for root signature creation; each backend returns its own concrete template type.
        virtual std::unique_ptr<RHIRootSignatureTemplateInfo> GetRootSignatureTemplateInfo() const = 0;

        /**
         * @brief Total number of descriptors across all quota types.
         *        This is the sum of DescriptorPoolSize::DescriptorCount.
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

        /**
         * @brief Allocate a descriptor slot of the given type.
         *        The returned Index is the index within the array of this type.
         *        Returns an invalid slot when the type has no quota or the quota is exhausted.
         */
        RHIDescriptorSlot AllocateSlot(RHIDescriptorQuotaType Type);

        /**
         * @brief Free a descriptor slot.
         *        Validates that the slot belongs to this heap, the type has a quota
         *        in this heap, and the index is in range; a freed index can be
         *        reused by later allocations.
         * @return true if the slot was freed; false when the slot belongs to another
         *         heap, the index is invalid, or the slot was already freed.
         */
        bool FreeSlot(const RHIDescriptorSlot& Slot);

        /**
         * @brief Create a constant buffer view at the given slot.
         * @param Slot Target slot; must belong to this descriptor heap and have type UniformBuffer.
         * @param Desc View description (buffer, offset and size).
         * @return true when the descriptor is written; false when the slot or description is invalid.
         */
        virtual bool CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc) = 0;

        /**
         * @brief Create a shader resource view at the given slot.
         * @param Slot Target slot; a buffer view requires StorageBuffer, a texture view requires SampledImage.
         * @param Desc View description (exactly one of Buffer or Texture; Desc.TextureView selects the texture subresource range).
         * @return true when the descriptor is written; false when the slot or description is invalid.
         */
        virtual bool CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc) = 0;

        /**
         * @brief Create an unordered access view at the given slot.
         * @param Slot Target slot; a buffer view requires StorageBuffer, a texture view requires StorageImage.
         * @param Desc View description (exactly one of Buffer or Texture; Desc.TextureView selects the texture subresource range).
         * @return true when the descriptor is written; false when the slot or description is invalid.
         */
        virtual bool CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc) = 0;

        /**
         * @brief Create a sampler descriptor at the given slot.
         * @param Slot Target slot; it must belong to this descriptor heap and have type Sampler.
         * @param Desc Sampler state description.
         * @return true when the descriptor is written; false on failure.
         */
        virtual bool CreateSampler(const RHIDescriptorSlot& Slot, const SamplerStateDesc& Desc) = 0;

    protected:
        // Total number of descriptor quota types.
        static constexpr size_t QuotaTypeCount = static_cast<size_t>(RHIDescriptorQuotaType::Count);

        // Owned per-type quotas (VkDescriptorPoolCreateInfo::pPoolSizes).
        std::vector<DescriptorPoolSize> PoolSizes;

        // Remaining allocatable descriptors per type, initialized from PoolSizes.
        std::vector<DescriptorPoolSize> RemainingPoolSizes;

        // Free slot indices per type (indices range from 0 to capacity - 1).
        std::array<std::vector<uint32_t>, QuotaTypeCount> FreeSlots;
    };
}
