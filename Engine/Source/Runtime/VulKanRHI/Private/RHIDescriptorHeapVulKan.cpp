#include "RHIDescriptorHeapVulKan.h"

#include "CoreMinimal.h"

#include <array>
#include <string>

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

        VkSamplerAddressMode ToVkAddressMode(SamplerAddressMode InMode)
        {
            switch (InMode)
            {
            case SamplerAddressMode::Wrap:       return VK_SAMPLER_ADDRESS_MODE_REPEAT;
            case SamplerAddressMode::Mirror:     return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            case SamplerAddressMode::Clamp:      return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            case SamplerAddressMode::Border:     return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            case SamplerAddressMode::MirrorOnce: return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
            default:                             return VK_SAMPLER_ADDRESS_MODE_REPEAT;
            }
        }

        // Vulkan core only provides transparent black and opaque black/white; other colors need VK_EXT_custom_border_color.
        VkBorderColor ToVkBorderColor(const float InColor[4])
        {
            if (InColor[3] == 0.0f)
            {
                return VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
            }
            const bool bWhite = InColor[0] == 1.0f && InColor[1] == 1.0f && InColor[2] == 1.0f;
            return bWhite ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
        }
    }

    DescriptorHeapVulKan::DescriptorHeapVulKan(const VkDevice* InDevice, const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIDescriptorHeap(InCreateInfo)
        , m_Device(InDevice)
    {
        ThrowIf(m_Device == nullptr || *m_Device == VK_NULL_HANDLE,
                "DescriptorHeapVulKan requires a valid VkDevice");

        m_BindingByType.fill(UINT32_MAX);

        // Initialize the slot-to-VkSampler mapping from the sampler quota.
        uint32_t SamplerQuota = 0;
        for (const DescriptorPoolSize& Size : GetPoolSizes())
        {
            if (Size.Type == RHIDescriptorQuotaType::Sampler)
            {
                SamplerQuota += Size.DescriptorCount;
            }
        }
        m_Samplers.assign(SamplerQuota, VK_NULL_HANDLE);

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
            for (VkSampler& Sampler : m_Samplers)
            {
                if (Sampler != VK_NULL_HANDLE)
                {
                    vkDestroySampler(*m_Device, Sampler, nullptr);
                    Sampler = VK_NULL_HANDLE;
                }
            }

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

    bool DescriptorHeapVulKan::CreateSampler(const RHIDescriptorSlot& Slot, const SamplerStateDesc& Desc)
    {
        if (m_Device == nullptr || !Slot.IsValid() || Slot.Heap != this || Slot.Type != RHIDescriptorQuotaType::Sampler)
        {
            return false;
        }

        const uint32_t Binding = GetBinding(RHIDescriptorQuotaType::Sampler);
        if (Binding == UINT32_MAX || Slot.Index >= m_Samplers.size())
        {
            return false;
        }

        ThrowIf(Desc.MaxAnisotropy < 1 || Desc.MaxAnisotropy > 16,
            "CreateSampler: MaxAnisotropy must be in [1, 16]");
        ThrowIf(Desc.MinLOD > Desc.MaxLOD,
            "CreateSampler: MinLOD must not exceed MaxLOD");

        VkFilter MinFilter = VK_FILTER_LINEAR;
        VkFilter MagFilter = VK_FILTER_LINEAR;
        VkSamplerMipmapMode MipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        VkBool32 AnisotropyEnable = VK_FALSE;
        switch (Desc.Filter)
        {
        case SamplerFilter::Point:
            MinFilter = VK_FILTER_NEAREST;
            MagFilter = VK_FILTER_NEAREST;
            MipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            break;
        case SamplerFilter::Bilinear:
            MipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            break;
        case SamplerFilter::Trilinear:
            break;
        case SamplerFilter::Anisotropic:
            AnisotropyEnable = VK_TRUE;
            break;
        default:
            break;
        }

        VkSamplerCreateInfo SamplerInfo{};
        SamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        SamplerInfo.magFilter = MagFilter;
        SamplerInfo.minFilter = MinFilter;
        SamplerInfo.mipmapMode = MipmapMode;
        SamplerInfo.addressModeU = ToVkAddressMode(Desc.AddressU);
        SamplerInfo.addressModeV = ToVkAddressMode(Desc.AddressV);
        SamplerInfo.addressModeW = ToVkAddressMode(Desc.AddressW);
        SamplerInfo.mipLodBias = Desc.MipLODBias;
        SamplerInfo.anisotropyEnable = AnisotropyEnable;
        SamplerInfo.maxAnisotropy = AnisotropyEnable == VK_TRUE ? static_cast<float>(Desc.MaxAnisotropy) : 1.0f;
        // Match the D3D12 path: only regular samplers are created for now, comparison sampling is disabled.
        SamplerInfo.compareEnable = VK_FALSE;
        SamplerInfo.compareOp = static_cast<VkCompareOp>(Desc.ComparisonFunc);
        SamplerInfo.minLod = Desc.MinLOD;
        SamplerInfo.maxLod = Desc.MaxLOD;
        SamplerInfo.borderColor = ToVkBorderColor(Desc.BorderColor);
        SamplerInfo.unnormalizedCoordinates = VK_FALSE;

        VkSampler Sampler = VK_NULL_HANDLE;
        const VkResult Result = vkCreateSampler(*m_Device, &SamplerInfo, nullptr, &Sampler);
        if (Result != VK_SUCCESS)
        {
            Core::ErrorCapture::Capture("CreateSampler: vkCreateSampler failed (VkResult=" + std::to_string(Result) + ")");
            return false;
        }

        // Release the previous sampler when the same slot is written again.
        if (m_Samplers[Slot.Index] != VK_NULL_HANDLE)
        {
            vkDestroySampler(*m_Device, m_Samplers[Slot.Index], nullptr);
        }
        m_Samplers[Slot.Index] = Sampler;

        VkDescriptorImageInfo ImageInfo{};
        ImageInfo.sampler = Sampler;
        ImageInfo.imageView = VK_NULL_HANDLE;
        ImageInfo.imageLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VkWriteDescriptorSet Write{};
        Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Write.dstSet = m_DescriptorSet;
        Write.dstBinding = Binding;
        Write.dstArrayElement = Slot.Index;
        Write.descriptorCount = 1;
        Write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        Write.pImageInfo = &ImageInfo;

        vkUpdateDescriptorSets(*m_Device, 1, &Write, 0, nullptr);
        return true;
    }
}
