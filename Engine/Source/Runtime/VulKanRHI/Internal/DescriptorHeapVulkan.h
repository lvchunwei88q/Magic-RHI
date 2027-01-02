#pragma once

#include "ResourceVulkan.h"
#include <RHIDescriptorHeap.h>

#include <array>
#include <memory>
#include <vector>

namespace RHI
{
    /**
     * @brief Vulkan descriptor pool, layout and global descriptor set.
     *
     * One RHI quota pool maps to a single VkDescriptorPool, a single
     * VkDescriptorSetLayout whose bindings follow the quota table (one binding
     * per present descriptor type, one array of descriptors per binding), and
     * one global VkDescriptorSet allocated from the pool.
     */
    class DescriptorHeapVulkan : public RHIDescriptorHeap
    {
    public:
        DescriptorHeapVulkan(const VkDevice* InDevice,
                             const VkPhysicalDevice* InPhysicalDevice,
                             const DescriptorPoolCreateInfo& InCreateInfo);
        ~DescriptorHeapVulkan() override;

        VkDescriptorPool GetPool() const { return m_Pool; }
        VkDescriptorSetLayout GetSetLayout() const { return m_SetLayout; }
        VkDescriptorSet GetDescriptorSet() const { return m_DescriptorSet; }

        // Returns template info for root signature creation from this heap; it carries per-type quota capacity and the global descriptor set layout.
        std::unique_ptr<RHIRootSignatureTemplateInfo> GetRootSignatureTemplateInfo() const override;

        /** Binding number assigned to a quota type; UINT32_MAX when the type is absent. */
        uint32_t GetBinding(RHIDescriptorQuotaType Type) const
        {
            const uint32_t TypeIndex = static_cast<uint32_t>(Type);
            if (TypeIndex >= m_BindingByType.size())
            {
                return UINT32_MAX;
            }
            return m_BindingByType[TypeIndex];
        }

        // Return the fixed binding number for each quota type, independent of whether the heap actually contains that type.
        static constexpr uint32_t GetFixedBinding(RHIDescriptorQuotaType Type)
        {
            return Type == RHIDescriptorQuotaType::Count ? UINT32_MAX : static_cast<uint32_t>(Type);
        }

        bool CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc) override;
        bool CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc) override;
        bool CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc) override;
        bool CreateSampler(const RHIDescriptorSlot& Slot, const SamplerStateDesc& Desc) override;

    private:
        // Validate that the slot belongs to this heap and has the expected descriptor type and quota.
        bool ValidateSlot(const RHIDescriptorSlot& Slot, RHIDescriptorQuotaType ExpectedType, const char* FunctionName) const;

        // Validate the byte range and alignment, then write one uniform / storage buffer descriptor.
        bool WriteBufferDescriptor(const char* FunctionName, const RHIDescriptorSlot& Slot,
                                   const RHIBuffer* Buffer, uint64_t Offset, uint64_t SizeInBytes);

        // Validate the texture and view description, then create the VkImageView for the requested range.
        bool CreateTextureImageView(const char* FunctionName, const TextureVulkan* Texture,
                                    const TextureViewDesc& ViewDesc, bool bStorageView,
                                    VkImageView& OutImageView) const;

        // Store a new VkImageView in the slot array, destroying the previous view.
        void ReplaceImageView(std::vector<VkImageView>& ImageViews, uint32_t Index, VkImageView NewImageView);

        const VkDevice* m_Device = nullptr;
        VkDescriptorPool m_Pool = VK_NULL_HANDLE;
        VkDescriptorSetLayout m_SetLayout = VK_NULL_HANDLE;
        VkDescriptorSet m_DescriptorSet = VK_NULL_HANDLE;

        // VkSampler created for each sampler slot; all are destroyed when the heap is destroyed.
        std::vector<VkSampler> m_Samplers;

        // VkImageView created for each sampled-image / storage-image slot; released on overwrite or heap destruction.
        std::vector<VkImageView> m_SampledImageViews;
        std::vector<VkImageView> m_StorageImageViews;

        // Quota per descriptor type, used to bounds-check slots that own no native object array.
        std::array<uint32_t, static_cast<size_t>(RHIDescriptorQuotaType::Count)> m_CountByType{};

        // Maps RHIDescriptorQuotaType ordinal -> binding number in m_SetLayout.
        std::array<uint32_t, static_cast<size_t>(RHIDescriptorQuotaType::Count)> m_BindingByType{};

        // Buffer offset alignments read from VkPhysicalDeviceLimits.
        uint32_t m_UniformBufferOffsetAlignment = 0;
        uint32_t m_StorageBufferOffsetAlignment = 0;
    };
}
