#pragma once

#include "Common/VulkanRHI_API.h"
#include <RHIRootSignature.h>
#include <vulkan/vulkan.h>
#include <array>
#include <vector>

namespace RHI
{
    // Vulkan root signature template info: needs the descriptor heap's physical quota counts and global descriptor set layout.
    struct RHIRootSignatureTemplateInfoVulkan final : RHIRootSignatureTemplateInfo
    {
        // Physical capacity of each descriptor quota type in the heap, indexed by RHIDescriptorQuotaType.
        RHIRootSignatureQuotaCounts QuotaCounts{};

        // The descriptor heap's global VkDescriptorSetLayout; borrowed only while creating VkPipelineLayout, ownership is not transferred.
        VkDescriptorSetLayout SetLayout = VK_NULL_HANDLE;
    };

    // Vulkan-side binding information for a root constants parameter; index matches RootSignatureDesc.Parameters.
    struct RootParameterSlotVK
    {
        // Index of the push constant range used by this parameter.
        uint32_t PushRangeIndex = 0;
        // Number of 32-bit values occupied by this parameter.
        uint32_t PushConstantCount32 = 0;
    };

    // Vulkan root signature object whose main product is VkPipelineLayout.
    // Descriptor tables use the global VkDescriptorSetLayout provided by the template info to create the pipeline layout;
    // the root signature does not hold a descriptor heap pointer.
    class RHIRootSignatureVulkan final : public RHIRootSignature
    {
    public:
        RHIRootSignatureVulkan() = default;
        ~RHIRootSignatureVulkan() override;

        bool Initialize(Device* device, const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo) override;
        void Shutdown() override;
        bool IsValid() const override;

        VkPipelineLayout GetPipelineLayout() const { return m_PipelineLayout; }
        uint32_t GetParamCount() const { return static_cast<uint32_t>(m_ParamSlots.size()); }
        const RootParameterSlotVK& GetParamSlot(uint32_t rootParamIndex) const { return m_ParamSlots[rootParamIndex]; }
        uint32_t GetPushConstantRangeCount() const { return static_cast<uint32_t>(m_PushConstantRanges.size()); }
        const VkPushConstantRange& GetPushConstantRange(uint32_t rangeIndex) const { return m_PushConstantRanges[rangeIndex]; }

        // Returns the logical root signature quota for a type; undeclared types return 0.
        uint32_t GetDescriptorQuotaCount(RHIDescriptorQuotaType quotaType) const
        {
            const uint32_t typeIndex = static_cast<uint32_t>(quotaType);
            if (typeIndex >= m_DescriptorQuotaCounts.size())
            {
                return 0u;
            }
            return m_DescriptorQuotaCounts[typeIndex];
        }

        VkDevice GetDevice() const { return m_Device != nullptr ? *m_Device : VK_NULL_HANDLE; }

    private:
        const VkDevice* m_Device = nullptr;
        VkPipelineLayout m_PipelineLayout = VK_NULL_HANDLE;

        // Same length as RootSignatureDesc.Parameters; records the Vulkan binding for each explicit root parameter.
        std::vector<RootParameterSlotVK> m_ParamSlots;

        // Each root constants parameter maps to a non-overlapping push constant range.
        std::vector<VkPushConstantRange> m_PushConstantRanges;

        // Logical root signature quota indexed by quota type.
        std::array<uint32_t, static_cast<size_t>(RHIDescriptorQuotaType::Count)> m_DescriptorQuotaCounts{};
    };
}
