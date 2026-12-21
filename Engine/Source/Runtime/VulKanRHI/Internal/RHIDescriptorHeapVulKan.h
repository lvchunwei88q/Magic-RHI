#pragma once

#include "RHIResourceVulKan.h"
#include <RHIDescriptorHeap.h>

#include <array>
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
    class DescriptorHeapVulKan : public RHIDescriptorHeap
    {
    public:
        DescriptorHeapVulKan(const VkDevice* InDevice, const DescriptorPoolCreateInfo& InCreateInfo);
        ~DescriptorHeapVulKan() override;

        VkDescriptorPool GetPool() const { return m_Pool; }
        VkDescriptorSetLayout GetSetLayout() const { return m_SetLayout; }
        VkDescriptorSet GetDescriptorSet() const { return m_DescriptorSet; }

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

        bool CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc) override;
        bool CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc) override;
        bool CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc) override;
        bool CreateSampler(const RHIDescriptorSlot& Slot, const SamplerStateDesc& Desc) override;

    private:
        const VkDevice* m_Device = nullptr;
        VkDescriptorPool m_Pool = VK_NULL_HANDLE;
        VkDescriptorSetLayout m_SetLayout = VK_NULL_HANDLE;
        VkDescriptorSet m_DescriptorSet = VK_NULL_HANDLE;

        // VkSampler created for each sampler slot; all are destroyed when the heap is destroyed.
        std::vector<VkSampler> m_Samplers;

        // Maps RHIDescriptorQuotaType ordinal -> binding number in m_SetLayout.
        std::array<uint32_t, static_cast<size_t>(RHIDescriptorQuotaType::Count)> m_BindingByType{};
    };
}
