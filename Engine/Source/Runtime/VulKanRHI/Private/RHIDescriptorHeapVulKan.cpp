#include "RHIDescriptorHeapVulKan.h"

#include "CoreMinimal.h"
#include "VulkanStateConversion.h"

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

        // 转换调用方选择的视图 aspect；ResolveTextureViewDesc 已经校验过它与纹理格式是否匹配。
        VkImageAspectFlags ToVkImageAspectMask(RHIImageAspect InAspect)
        {
            switch (InAspect)
            {
            case RHIImageAspect::Color:        return VK_IMAGE_ASPECT_COLOR_BIT;
            case RHIImageAspect::Depth:        return VK_IMAGE_ASPECT_DEPTH_BIT;
            case RHIImageAspect::Stencil:      return VK_IMAGE_ASPECT_STENCIL_BIT;
            case RHIImageAspect::DepthStencil: return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
            default:                           return VK_IMAGE_ASPECT_COLOR_BIT;
            }
        }

        VkImageViewType ToVkImageViewType(TextureViewType InType)
        {
            switch (InType)
            {
            case TextureViewType::Texture2D:
            case TextureViewType::Texture2DMS:
                return VK_IMAGE_VIEW_TYPE_2D;
            case TextureViewType::Texture2DArray:
            case TextureViewType::Texture2DMSArray:
                return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
            case TextureViewType::Texture3D:
                return VK_IMAGE_VIEW_TYPE_3D;
            default:
                return VK_IMAGE_VIEW_TYPE_2D;
            }
        }

        // Resolve the byte range of a buffer view; SizeInBytes == 0 means the remaining size.
        bool ResolveBufferViewRange(const char* FunctionName,
                                    const RHIBuffer* Buffer,
                                    uint64_t Offset,
                                    uint64_t SizeInBytes,
                                    uint64_t& OutSizeInBytes)
        {
            if (Buffer == nullptr)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": buffer is null");
                return false;
            }

            const uint64_t BufferSize = Buffer->GetSize();
            if (Offset >= BufferSize)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": offset " + std::to_string(Offset) +
                    " is outside the buffer of " + std::to_string(BufferSize) + " bytes");
                return false;
            }

            const uint64_t Remaining = BufferSize - Offset;
            const uint64_t ResolvedSize = SizeInBytes == 0 ? Remaining : SizeInBytes;
            if (ResolvedSize == 0 || ResolvedSize > Remaining)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": view range [" + std::to_string(Offset) +
                    ", " + std::to_string(Offset + ResolvedSize) + ") exceeds the buffer size " +
                    std::to_string(BufferSize) + " bytes");
                return false;
            }

            OutSizeInBytes = ResolvedSize;
            return true;
        }
    }

    DescriptorHeapVulKan::DescriptorHeapVulKan(const VkDevice* InDevice,
                                               const VkPhysicalDevice* InPhysicalDevice,
                                               const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIDescriptorHeap(InCreateInfo)
        , m_Device(InDevice)
    {
        ThrowIf(m_Device == nullptr || *m_Device == VK_NULL_HANDLE,
                "DescriptorHeapVulKan requires a valid VkDevice");
        ThrowIf(InPhysicalDevice == nullptr || *InPhysicalDevice == VK_NULL_HANDLE,
                "DescriptorHeapVulKan requires a valid VkPhysicalDevice");

        VkPhysicalDeviceProperties Properties{};
        vkGetPhysicalDeviceProperties(*InPhysicalDevice, &Properties);
        m_UniformBufferOffsetAlignment = Properties.limits.minUniformBufferOffsetAlignment;
        m_StorageBufferOffsetAlignment = Properties.limits.minStorageBufferOffsetAlignment;

        m_BindingByType.fill(UINT32_MAX);
        m_CountByType.fill(0);

        constexpr uint32_t QuotaCount = static_cast<uint32_t>(RHIDescriptorQuotaType::Count);

        // Merge repeated quota entries so each VkDescriptorType appears at
        // most once in VkDescriptorPoolCreateInfo::pPoolSizes.
        for (const DescriptorPoolSize& Size : GetPoolSizes())
        {
            const uint32_t TypeIndex = static_cast<uint32_t>(Size.Type);
            if (TypeIndex < QuotaCount)
            {
                m_CountByType[TypeIndex] += Size.DescriptorCount;
            }
        }

        // Initialize per-slot native object arrays from each type's quota.
        m_Samplers.assign(m_CountByType[static_cast<size_t>(RHIDescriptorQuotaType::Sampler)], VK_NULL_HANDLE);
        m_SampledImageViews.assign(m_CountByType[static_cast<size_t>(RHIDescriptorQuotaType::SampledImage)], VK_NULL_HANDLE);
        m_StorageImageViews.assign(m_CountByType[static_cast<size_t>(RHIDescriptorQuotaType::StorageImage)], VK_NULL_HANDLE);

        std::vector<VkDescriptorPoolSize> VkPoolSizes;
        VkPoolSizes.reserve(QuotaCount);

        std::vector<VkDescriptorSetLayoutBinding> VkLayoutBindings;
        VkLayoutBindings.reserve(QuotaCount);

        for (uint32_t i = 0; i < QuotaCount; ++i)
        {
            if (m_CountByType[i] == 0)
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
            VkSize.descriptorCount = m_CountByType[i];
            VkPoolSizes.push_back(VkSize);

            // One binding per present descriptor type; the binding number is
            // assigned in type order and its descriptorCount is the quota size.
            const uint32_t Binding = static_cast<uint32_t>(VkLayoutBindings.size());
            VkDescriptorSetLayoutBinding VkBinding{};
            VkBinding.binding = Binding;
            VkBinding.descriptorType = VkType;
            VkBinding.descriptorCount = m_CountByType[i];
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

            const auto DestroyImageViews = [this](std::vector<VkImageView>& ImageViews)
            {
                for (VkImageView& ImageView : ImageViews)
                {
                    if (ImageView != VK_NULL_HANDLE)
                    {
                        vkDestroyImageView(*m_Device, ImageView, nullptr);
                        ImageView = VK_NULL_HANDLE;
                    }
                }
            };
            DestroyImageViews(m_SampledImageViews);
            DestroyImageViews(m_StorageImageViews);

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

    bool DescriptorHeapVulKan::ValidateSlot(const RHIDescriptorSlot& Slot,
                                            RHIDescriptorQuotaType ExpectedType,
                                            const char* FunctionName) const
    {
        if (!Slot.IsValid() || Slot.Heap != this || Slot.Type != ExpectedType)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": slot does not belong to this heap or has an unexpected descriptor type");
            return false;
        }
        if (GetBinding(ExpectedType) == UINT32_MAX ||
            Slot.Index >= m_CountByType[static_cast<size_t>(ExpectedType)])
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": descriptor heap has no quota for the required descriptor type or the slot index is out of range");
            return false;
        }
        return true;
    }

    bool DescriptorHeapVulKan::WriteBufferDescriptor(const char* FunctionName,
                                                     const RHIDescriptorSlot& Slot,
                                                     const BufferVulKan* Buffer,
                                                     uint64_t Offset,
                                                     uint64_t SizeInBytes)
    {
        if (Buffer == nullptr || Buffer->GetBuffer() == VK_NULL_HANDLE)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) + ": buffer is null or not a Vulkan buffer");
            return false;
        }

        uint64_t ResolvedSize = 0;
        if (!ResolveBufferViewRange(FunctionName, Buffer, Offset, SizeInBytes, ResolvedSize))
        {
            return false;
        }

        const uint32_t Stride = Buffer->GetStride();
        if (Slot.Type == RHIDescriptorQuotaType::UniformBuffer)
        {
            // Match D3D12 constant buffer view rules: offsets and sizes must be multiples of 256 bytes.
            const uint64_t RequiredAlignment =
                m_UniformBufferOffsetAlignment > 256 ? m_UniformBufferOffsetAlignment : 256;
            if ((Offset % RequiredAlignment) != 0 || (ResolvedSize % 256) != 0)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": constant buffer view offset and size must be multiples of 256 bytes and satisfy the device offset alignment");
                return false;
            }
            if (ResolvedSize > UINT32_MAX)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": constant buffer view size exceeds the 4 GiB descriptor limit");
                return false;
            }
        }
        else
        {
            const uint64_t RequiredAlignment = m_StorageBufferOffsetAlignment > 0 ? m_StorageBufferOffsetAlignment : 1;
            if ((Offset % RequiredAlignment) != 0)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": storage buffer view offset must be a multiple of the device storage buffer offset alignment");
                return false;
            }

            if (Stride == 0)
            {
                if ((Offset % 4) != 0 || (ResolvedSize % 4) != 0)
                {
                    Core::ErrorCapture::Capture(std::string(FunctionName) +
                        ": raw buffer view offset and size must be multiples of 4 bytes");
                    return false;
                }
                if (ResolvedSize > UINT32_MAX)
                {
                    Core::ErrorCapture::Capture(std::string(FunctionName) +
                        ": raw buffer view size exceeds the 4 GiB descriptor limit");
                    return false;
                }
            }
            else
            {
                if ((Stride % 4) != 0 || (Offset % Stride) != 0 || (ResolvedSize % Stride) != 0)
                {
                    Core::ErrorCapture::Capture(std::string(FunctionName) +
                        ": structured buffer view requires a 4-byte-multiple stride and stride-aligned offset and size");
                    return false;
                }
                if ((Offset / Stride) > UINT32_MAX || (ResolvedSize / Stride) > UINT32_MAX)
                {
                    Core::ErrorCapture::Capture(std::string(FunctionName) +
                        ": structured buffer view element index or count exceeds the 4 GiB descriptor limit");
                    return false;
                }
            }
        }

        VkDescriptorBufferInfo BufferInfo{};
        BufferInfo.buffer = Buffer->GetBuffer();
        BufferInfo.offset = Offset;
        BufferInfo.range = ResolvedSize;

        VkWriteDescriptorSet Write{};
        Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Write.dstSet = m_DescriptorSet;
        Write.dstBinding = GetBinding(Slot.Type);
        Write.dstArrayElement = Slot.Index;
        Write.descriptorCount = 1;
        Write.descriptorType = ToVulkanDescriptorType(Slot.Type);
        Write.pBufferInfo = &BufferInfo;

        vkUpdateDescriptorSets(*m_Device, 1, &Write, 0, nullptr);
        return true;
    }

    bool DescriptorHeapVulKan::CreateTextureImageView(const char* FunctionName,
                                                      const TextureVulKan* Texture,
                                                      const TextureViewDesc& ViewDesc,
                                                      bool bStorageView,
                                                      VkImageView& OutImageView) const
    {
        if (Texture == nullptr || Texture->GetImage() == VK_NULL_HANDLE)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) + ": texture is null or not a Vulkan texture");
            return false;
        }

        const TextureDesc Desc = Texture->GetDesc();
        const TextureUsage RequiredUsage = bStorageView ? TextureUsage::UnorderedAccess : TextureUsage::ShaderResource;
        if (!EnumHasAnyFlags(Desc.Usage, RequiredUsage))
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                (bStorageView
                    ? ": texture was not created with TextureUsage::UnorderedAccess"
                    : ": texture was not created with TextureUsage::ShaderResource"));
            return false;
        }

        ResolvedTextureViewDesc ResolvedView{};
        std::string ViewError;
        if (!ResolveTextureViewDesc(Desc, ViewDesc, bStorageView, ResolvedView, ViewError))
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) + ": " + ViewError);
            return false;
        }
        if (bStorageView && (ResolvedView.ViewType == TextureViewType::Texture2DMS ||
                             ResolvedView.ViewType == TextureViewType::Texture2DMSArray))
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": Vulkan storage image views cannot address a multisampled texture");
            return false;
        }

        VkImageViewCreateInfo ViewInfo{};
        ViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ViewInfo.image = Texture->GetImage();
        ViewInfo.viewType = ToVkImageViewType(ResolvedView.ViewType);
        ViewInfo.format = Texture->GetVkFormat();
        ViewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        ViewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        ViewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        ViewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        ViewInfo.subresourceRange.aspectMask = ToVkImageAspectMask(ResolvedView.Aspect);
        ViewInfo.subresourceRange.baseMipLevel = ResolvedView.BaseMipLevel;
        ViewInfo.subresourceRange.levelCount = ResolvedView.MipLevelCount;
        ViewInfo.subresourceRange.baseArrayLayer = ResolvedView.BaseArrayLayer;
        ViewInfo.subresourceRange.layerCount = ResolvedView.ViewType == TextureViewType::Texture3D
            ? 1
            : ResolvedView.ArrayLayerCount;

        VkImageView ImageView = VK_NULL_HANDLE;
        const VkResult Result = vkCreateImageView(*m_Device, &ViewInfo, nullptr, &ImageView);
        if (Result != VK_SUCCESS)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": vkCreateImageView failed (VkResult=" + std::to_string(Result) + ")");
            return false;
        }

        OutImageView = ImageView;
        return true;
    }

    void DescriptorHeapVulKan::ReplaceImageView(std::vector<VkImageView>& ImageViews, uint32_t Index, VkImageView NewImageView)
    {
        if (Index >= ImageViews.size())
        {
            // Slots are bounds-checked before the view is created; release defensively in case that ever changes.
            if (NewImageView != VK_NULL_HANDLE)
            {
                vkDestroyImageView(*m_Device, NewImageView, nullptr);
            }
            return;
        }

        if (ImageViews[Index] != VK_NULL_HANDLE)
        {
            vkDestroyImageView(*m_Device, ImageViews[Index], nullptr);
        }
        ImageViews[Index] = NewImageView;
    }

    bool DescriptorHeapVulKan::CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc)
    {
        constexpr const char* FunctionName = "CreateConstantBufferView";
        if (m_Device == nullptr || *m_Device == VK_NULL_HANDLE ||
            !ValidateSlot(Slot, RHIDescriptorQuotaType::UniformBuffer, FunctionName))
        {
            return false;
        }

        const BufferVulKan* VkBuffer = SafeCast<BufferVulKan>(Desc.Buffer);
        return WriteBufferDescriptor(FunctionName, Slot, VkBuffer, Desc.Offset, Desc.SizeInBytes);
    }

    bool DescriptorHeapVulKan::CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc)
    {
        constexpr const char* FunctionName = "CreateShaderResourceView";
        if (m_Device == nullptr || *m_Device == VK_NULL_HANDLE)
        {
            return false;
        }

        const bool bHasBuffer = Desc.Buffer != nullptr;
        const bool bHasTexture = Desc.Texture != nullptr;
        if (bHasBuffer == bHasTexture)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": ShaderResourceViewDesc must set exactly one of Buffer or Texture");
            return false;
        }

        if (bHasBuffer)
        {
            if (!ValidateSlot(Slot, RHIDescriptorQuotaType::StorageBuffer, FunctionName))
            {
                return false;
            }
            const BufferVulKan* VkBuffer = SafeCast<BufferVulKan>(Desc.Buffer);
            return WriteBufferDescriptor(FunctionName, Slot, VkBuffer, Desc.Offset, Desc.SizeInBytes);
        }

        if (!ValidateSlot(Slot, RHIDescriptorQuotaType::SampledImage, FunctionName))
        {
            return false;
        }

        const TextureVulKan* VkTexture = SafeCast<TextureVulKan>(Desc.Texture);
        VkImageView ImageView = VK_NULL_HANDLE;
        if (!CreateTextureImageView(FunctionName, VkTexture, Desc.TextureView, false, ImageView))
        {
            return false;
        }

        VkDescriptorImageInfo ImageInfo{};
        ImageInfo.sampler = VK_NULL_HANDLE;
        ImageInfo.imageView = ImageView;
        ImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkWriteDescriptorSet Write{};
        Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Write.dstSet = m_DescriptorSet;
        Write.dstBinding = GetBinding(RHIDescriptorQuotaType::SampledImage);
        Write.dstArrayElement = Slot.Index;
        Write.descriptorCount = 1;
        Write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        Write.pImageInfo = &ImageInfo;

        vkUpdateDescriptorSets(*m_Device, 1, &Write, 0, nullptr);

        // Release the previous image view when the same slot is written again.
        ReplaceImageView(m_SampledImageViews, Slot.Index, ImageView);
        return true;
    }

    bool DescriptorHeapVulKan::CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc)
    {
        constexpr const char* FunctionName = "CreateUnorderedAccessView";
        if (m_Device == nullptr || *m_Device == VK_NULL_HANDLE)
        {
            return false;
        }

        const bool bHasBuffer = Desc.Buffer != nullptr;
        const bool bHasTexture = Desc.Texture != nullptr;
        if (bHasBuffer == bHasTexture)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": UnorderedAccessViewDesc must set exactly one of Buffer or Texture");
            return false;
        }

        if (bHasBuffer)
        {
            if (!ValidateSlot(Slot, RHIDescriptorQuotaType::StorageBuffer, FunctionName))
            {
                return false;
            }
            const BufferVulKan* VkBuffer = SafeCast<BufferVulKan>(Desc.Buffer);
            return WriteBufferDescriptor(FunctionName, Slot, VkBuffer, Desc.Offset, Desc.SizeInBytes);
        }

        if (!ValidateSlot(Slot, RHIDescriptorQuotaType::StorageImage, FunctionName))
        {
            return false;
        }

        const TextureVulKan* VkTexture = SafeCast<TextureVulKan>(Desc.Texture);
        VkImageView ImageView = VK_NULL_HANDLE;
        if (!CreateTextureImageView(FunctionName, VkTexture, Desc.TextureView, true, ImageView))
        {
            return false;
        }

        VkDescriptorImageInfo ImageInfo{};
        ImageInfo.sampler = VK_NULL_HANDLE;
        ImageInfo.imageView = ImageView;
        ImageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkWriteDescriptorSet Write{};
        Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Write.dstSet = m_DescriptorSet;
        Write.dstBinding = GetBinding(RHIDescriptorQuotaType::StorageImage);
        Write.dstArrayElement = Slot.Index;
        Write.descriptorCount = 1;
        Write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        Write.pImageInfo = &ImageInfo;

        vkUpdateDescriptorSets(*m_Device, 1, &Write, 0, nullptr);

        // Release the previous image view when the same slot is written again.
        ReplaceImageView(m_StorageImageViews, Slot.Index, ImageView);
        return true;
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
