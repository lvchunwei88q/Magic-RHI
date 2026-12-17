#include "RHIDescriptorHeapVulKan.h"

#include <array>

namespace RHI
{
    namespace
    {
        VkDescriptorType ToVulkanDescriptorType(RHIDescriptorQuotaType InType)
        {
            switch (InType)
            {
            case RHIDescriptorQuotaType::Sampler:             return VK_DESCRIPTOR_TYPE_SAMPLER;
            case RHIDescriptorQuotaType::SampledImage:        return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            case RHIDescriptorQuotaType::StorageImage:        return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            case RHIDescriptorQuotaType::UniformTexelBuffer:  return VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
            case RHIDescriptorQuotaType::StorageTexelBuffer:  return VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
            case RHIDescriptorQuotaType::UniformBuffer:       return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            case RHIDescriptorQuotaType::StorageBuffer:       return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            default:                                          return VK_DESCRIPTOR_TYPE_MAX_ENUM;
            }
        }
    }

    DescriptorHeapVulKan::DescriptorHeapVulKan(const VkDevice* InDevice, const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIDescriptorHeap(InCreateInfo)
        , m_Device(InDevice)
    {
        ThrowIf(m_Device == nullptr || *m_Device == VK_NULL_HANDLE,
                "DescriptorHeapVulKan requires a valid VkDevice");

        // A pool with zero sets cannot hand out any descriptor sets; treat it
        // as invalid arguments to match the D3D12 empty-pool validation.
        ThrowIf(GetMaxSets() == 0,
                "DescriptorHeapVulKan: MaxSets must be greater than 0");

        constexpr uint32_t QuotaCount = static_cast<uint32_t>(RHIDescriptorQuotaType::Count);

        // Merge repeated quota entries so each VkDescriptorType appears at
        // most once in VkDescriptorPoolCreateInfo::pPoolSizes.
        std::array<uint32_t, QuotaCount> Counts{};
        for (const DescriptorPoolSize& Size : GetPoolSizes())
        {
            const uint32_t TypeIndex = static_cast<uint32_t>(Size.Type);
            if (TypeIndex < QuotaCount)
            {
                Counts[TypeIndex] += Size.DescriptorCount;
            }
        }

        std::vector<VkDescriptorPoolSize> VkPoolSizes;
        VkPoolSizes.reserve(QuotaCount);

        for (uint32_t i = 0; i < QuotaCount; ++i)
        {
            if (Counts[i] == 0)
            {
                continue;
            }

            const VkDescriptorType VkType =
                ToVulkanDescriptorType(static_cast<RHIDescriptorQuotaType>(i));
            if (VkType == VK_DESCRIPTOR_TYPE_MAX_ENUM)
            {
                continue;
            }

            VkDescriptorPoolSize VkSize{};
            VkSize.type = VkType;
            VkSize.descriptorCount = Counts[i];
            VkPoolSizes.push_back(VkSize);
        }

        ThrowIf(VkPoolSizes.empty(),
                "DescriptorHeapVulKan: empty quota, at least one valid descriptor type is required");

        VkDescriptorPoolCreateInfo PoolInfo{};
        PoolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        // Allow individual descriptor sets to be freed, matching the
        // per-type capacity bookkeeping in RHIDescriptorHeap.
        PoolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        PoolInfo.maxSets = GetMaxSets();
        PoolInfo.poolSizeCount = static_cast<uint32_t>(VkPoolSizes.size());
        PoolInfo.pPoolSizes = VkPoolSizes.data();

        const VkResult Result = vkCreateDescriptorPool(*m_Device, &PoolInfo, nullptr, &m_Pool);
        if (Result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to create VkDescriptorPool");
        }
    }

    DescriptorHeapVulKan::~DescriptorHeapVulKan()
    {
        if (m_Pool != VK_NULL_HANDLE && m_Device != nullptr && *m_Device != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorPool(*m_Device, m_Pool, nullptr);
            m_Pool = VK_NULL_HANDLE;
        }
    }
}
