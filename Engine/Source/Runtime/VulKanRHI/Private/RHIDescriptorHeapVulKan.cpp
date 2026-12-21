#include "RHIDescriptorHeapVulKan.h"

#include <array>

namespace RHI
{
    namespace
    {
        // The global bindless descriptor allocator currently uses one descriptor set.
        constexpr uint32_t kMaxDescriptorSets = 1;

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

        m_BindingByType.fill(UINT32_MAX);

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

        std::vector<VkDescriptorSetLayoutBinding> VkLayoutBindings;
        VkLayoutBindings.reserve(QuotaCount);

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

            // One binding per present descriptor type; the binding number is
            // assigned in type order and its descriptorCount is the quota size.
            const uint32_t Binding = static_cast<uint32_t>(VkLayoutBindings.size());
            VkDescriptorSetLayoutBinding VkBinding{};
            VkBinding.binding = Binding;
            VkBinding.descriptorType = VkType;
            VkBinding.descriptorCount = Counts[i];
            VkBinding.stageFlags = VK_SHADER_STAGE_ALL;
            VkBinding.pImmutableSamplers = nullptr;
            VkLayoutBindings.push_back(VkBinding);

            m_BindingByType[i] = Binding;
        }

        ThrowIf(VkPoolSizes.empty(),
                "DescriptorHeapVulKan: empty quota, at least one valid descriptor type is required");

        // One layout and one pool per RHI descriptor heap; the layout is
        // derived from the same merged quota table as the pool sizes.
        VkDescriptorSetLayoutCreateInfo LayoutInfo{};
        LayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        LayoutInfo.bindingCount = static_cast<uint32_t>(VkLayoutBindings.size());
        LayoutInfo.pBindings = VkLayoutBindings.data();

        VkResult Result = vkCreateDescriptorSetLayout(*m_Device, &LayoutInfo, nullptr, &m_SetLayout);
        if (Result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to create VkDescriptorSetLayout");
        }

        VkDescriptorPoolCreateInfo PoolInfo{};
        PoolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        // Allow individual descriptor sets to be freed, matching the
        // per-type capacity bookkeeping in RHIDescriptorHeap.
        PoolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        PoolInfo.maxSets = kMaxDescriptorSets;
        PoolInfo.poolSizeCount = static_cast<uint32_t>(VkPoolSizes.size());
        PoolInfo.pPoolSizes = VkPoolSizes.data();

        Result = vkCreateDescriptorPool(*m_Device, &PoolInfo, nullptr, &m_Pool);
        if (Result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to create VkDescriptorPool");
        }

        // The global descriptor heap owns one descriptor set allocated from
        // its pool.
        VkDescriptorSetAllocateInfo AllocateInfo{};
        AllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        AllocateInfo.descriptorPool = m_Pool;
        AllocateInfo.descriptorSetCount = kMaxDescriptorSets;
        AllocateInfo.pSetLayouts = &m_SetLayout;

        Result = vkAllocateDescriptorSets(*m_Device, &AllocateInfo, &m_DescriptorSet);
        if (Result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to allocate global VkDescriptorSet");
        }
    }

    DescriptorHeapVulKan::~DescriptorHeapVulKan()
    {
        if (m_Device != nullptr && *m_Device != VK_NULL_HANDLE)
        {
            if (m_Pool != VK_NULL_HANDLE)
            {
                // Destroying the pool frees the descriptor set allocated from it.
                vkDestroyDescriptorPool(*m_Device, m_Pool, nullptr);
                m_Pool = VK_NULL_HANDLE;
                m_DescriptorSet = VK_NULL_HANDLE;
            }

            if (m_SetLayout != VK_NULL_HANDLE)
            {
                vkDestroyDescriptorSetLayout(*m_Device, m_SetLayout, nullptr);
                m_SetLayout = VK_NULL_HANDLE;
            }
        }
    }

    bool DescriptorHeapVulKan::CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc)
    {
        (void)Slot;
        (void)Desc;
        return false;
    }

    bool DescriptorHeapVulKan::CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc)
    {
        (void)Slot;
        (void)Desc;
        return false;
    }

    bool DescriptorHeapVulKan::CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc)
    {
        (void)Slot;
        (void)Desc;
        return false;
    }
}
