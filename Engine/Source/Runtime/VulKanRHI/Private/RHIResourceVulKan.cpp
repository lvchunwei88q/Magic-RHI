#include <Common/Checker.h>
#include <cstring>
#include "RHICommandListVulKan.h"
#include "RHIVulKan.h"
#include "RHIFormatVulkan.h"
#include "VulkanStateConversion.h"

namespace RHI
{
    namespace
    {
        // Convert BufferHeapType to Vulkan memory property flags
        VkMemoryPropertyFlags ToVulkanMemoryPropertyFlags(BufferHeapType type)
        {
            switch (type)
            {
            case BufferHeapType::Default:
                return VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
            case BufferHeapType::Upload:
                return VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            case BufferHeapType::Readback:
                return VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
            default:
                return VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
            }
        }

        // Convert BufferBindFlag to Vulkan buffer usage flags
        VkBufferUsageFlags ToVulkanBufferUsageFlags(BufferBindFlag bindFlags)
        {
            VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

            if (EnumHasAnyFlags(bindFlags, BufferBindFlag::VertexBuffer))
                usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
            if (EnumHasAnyFlags(bindFlags, BufferBindFlag::IndexBuffer))
                usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
            if (EnumHasAnyFlags(bindFlags, BufferBindFlag::ConstantBuffer))
                usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
            if (EnumHasAnyFlags(bindFlags, BufferBindFlag::ShaderResource))
                usage |= VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT;
            if (EnumHasAnyFlags(bindFlags, BufferBindFlag::UnorderedAccess))
                usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

            return usage;
        }

        // Convert TextureUsage to Vulkan image usage flags
        VkImageUsageFlags ToVulkanImageUsageFlags(TextureUsage usage)
        {
            VkImageUsageFlags flags = 0;

            if (EnumHasAnyFlags(usage, TextureUsage::ShaderResource))
                flags |= VK_IMAGE_USAGE_SAMPLED_BIT;
            if (EnumHasAnyFlags(usage, TextureUsage::RenderTarget))
                flags |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            if (EnumHasAnyFlags(usage, TextureUsage::DepthStencil))
                flags |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            if (EnumHasAnyFlags(usage, TextureUsage::UnorderedAccess))
                flags |= VK_IMAGE_USAGE_STORAGE_BIT;
            if (EnumHasAnyFlags(usage, TextureUsage::CopySource))
                flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            if (EnumHasAnyFlags(usage, TextureUsage::CopyDest))
                flags |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;

            return flags;
        }

        VkSampleCountFlagBits ToVkSampleCount(uint32_t sampleCount)
        {
            switch (sampleCount)
            {
            case 1:  return VK_SAMPLE_COUNT_1_BIT;
            case 2:  return VK_SAMPLE_COUNT_2_BIT;
            case 4:  return VK_SAMPLE_COUNT_4_BIT;
            case 8:  return VK_SAMPLE_COUNT_8_BIT;
            case 16: return VK_SAMPLE_COUNT_16_BIT;
            case 32: return VK_SAMPLE_COUNT_32_BIT;
            case 64: return VK_SAMPLE_COUNT_64_BIT;
            default: return VK_SAMPLE_COUNT_1_BIT;
            }
        }

        // Find a suitable Vulkan memory type index
        uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties)
        {
            VkPhysicalDeviceMemoryProperties memProperties;
            vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

            for (uint32_t i = 0; i < memProperties.memoryTypeCount; ++i)
            {
                if ((typeFilter & (1u << i)) &&
                    (memProperties.memoryTypes[i].propertyFlags & properties) == properties)
                {
                    return i;
                }
            }

            ThrowErrorMessage("BufferVulKan: Failed to find suitable memory type");
            return UINT32_MAX;
        }

        // Helper: create a VkBuffer + VkDeviceMemory pair
        bool CreateBufferAndMemory(
            VkDevice device,
            VkPhysicalDevice physicalDevice,
            VkDeviceSize size,
            VkBufferUsageFlags usage,
            VkMemoryPropertyFlags properties,
            VkBuffer& outBuffer,
            VkDeviceMemory& outMemory)
        {
            VkBufferCreateInfo bufferInfo{};
            bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
            bufferInfo.size = size;
            bufferInfo.usage = usage;
            bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

            if (vkCreateBuffer(device, &bufferInfo, nullptr, &outBuffer) != VK_SUCCESS)
            {
                ThrowErrorMessage("BufferVulKan: Failed to create buffer");
                return false;
            }

            VkMemoryRequirements memRequirements;
            vkGetBufferMemoryRequirements(device, outBuffer, &memRequirements);

            VkMemoryAllocateInfo allocInfo{};
            allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            allocInfo.allocationSize = memRequirements.size;
            allocInfo.memoryTypeIndex = FindMemoryType(physicalDevice, memRequirements.memoryTypeBits, properties);

            if (vkAllocateMemory(device, &allocInfo, nullptr, &outMemory) != VK_SUCCESS)
            {
                ThrowErrorMessage("BufferVulKan: Failed to allocate buffer memory");
                vkDestroyBuffer(device, outBuffer, nullptr);
                outBuffer = VK_NULL_HANDLE;
                return false;
            }

            // Bind buffer memory Here, we’ll assume that a buffer is first bound to a corresponding memory handle (but for standard Vk, we are allowed to bind one memory handle to multiple buffers at the same time).
            vkBindBufferMemory(device, outBuffer, outMemory, 0);
            return true;
        }

        /**
        * @brief Put freshly created images into the given state with a single submit, then wait.
        *
        * Vulkan can only create an image in VK_IMAGE_LAYOUT_UNDEFINED, which no one can attach or
        * sample from. Rather than teaching every later barrier that the first one has to start from
        * UNDEFINED - a rule the caller cannot see and the backends cannot share - the transition is
        * done right where the image is created. It costs one submit per creation; correctness and a
        * contract without hidden first-use cases are worth more than that for now.
        */
        void InitializeImageLayoutsNow(DeviceVulKan& device, const std::vector<VkImage>& images,
                                RHITextureFormat format, RHIResourceState targetState)
        {
            if (images.empty())
                return;

            auto cmdPool = device.CreateCommandPool(RHICmdType::Graphics);
            auto cmdList = device.CreateCommandList(cmdPool);
            auto* vulkanList = SafeCast<CommandListVulKan>(cmdList.get());
            ThrowIf(vulkanList == nullptr, "InitializeImageLayoutsNow requires a Vulkan command list");

            // Graphic stage masks are used (COLOR_ATTACHMENT_OUTPUT for a render target, and so on), so
            // the barrier has to run on the graphics queue: a copy-only queue family cannot execute it,
            // and an EXCLUSIVE image would need an ownership transfer for the privilege.
            auto* pQueue = SafeCast<GraphicsCommandQueueVulKan>(device.GetFrameCommandQueue());
            ThrowIf(pQueue == nullptr, "InitializeImageLayoutsNow requires the Vulkan graphics queue");

            const VkImageAspectFlags aspectMask = GetImageAspectMask(format);

            cmdList->BeginRecording();
            for (VkImage image : images)
                RecordInitializeImageLayout(vulkanList->GetCommandBuffer(), image, aspectMask, targetState);
            cmdList->EndRecording();

            // Submitted straight to the queue instead of through ExecuteCommandLists: the frame queue's
            // submit consumes the swap chain's semaphores, which a creation-time transition must not.
            VkCommandBuffer commandBuffer = vulkanList->GetCommandBuffer();
            VkSubmitInfo submitInfo{};
            submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submitInfo.commandBufferCount = 1;
            submitInfo.pCommandBuffers = &commandBuffer;

            ThrowIf(vkQueueSubmit(pQueue->GetQueue(), 1, &submitInfo, VK_NULL_HANDLE) != VK_SUCCESS,
                "Failed to submit the initial image layout transition");
            ThrowIf(vkQueueWaitIdle(pQueue->GetQueue()) != VK_SUCCESS,
                "Failed while waiting for the initial image layout transition");
        }
    }

    // =====================================================================
    // device methods
    std::shared_ptr<RHISamplerState> DeviceVulKan::CreateSamplerState(const SamplerStateDesc& desc)
    {
        return nullptr;
    }

    void DeviceVulKan::DeleteSamplerState(std::shared_ptr<RHISamplerState>& samplerState)
    {
    }

    std::shared_ptr<RHIBuffer> DeviceVulKan::CreateBuffer(BufferDesc& desc, RHIMemoryPool* pool)
    {
        // Pool-aware allocation is wired when buffer creation moves to VMA.
        (void)pool;

        // Constant buffers need 256-byte alignment on Vulkan (minUniformBufferOffsetAlignment typically)
        auto isConstantBuffer = [](BufferBindFlag flag) -> bool {
            return EnumHasAnyFlags(flag, BufferBindFlag::ConstantBuffer);
        };

        desc.SizeInBytes = isConstantBuffer(desc.BindFlags) ? AlignUp(desc.SizeInBytes, 256) : desc.SizeInBytes;

        VkDevice device = *GetDevice();
        VkPhysicalDevice physicalDevice = *GetPhysicalDevice();

        VkBufferUsageFlags usage = ToVulkanBufferUsageFlags(desc.BindFlags);
        VkMemoryPropertyFlags memProps = ToVulkanMemoryPropertyFlags(desc.HeapType);

        VkBuffer bufferHandle = VK_NULL_HANDLE;
        VkDeviceMemory memoryHandle = VK_NULL_HANDLE;

        if (!CreateBufferAndMemory(device, physicalDevice, desc.SizeInBytes, usage, memProps, bufferHandle, memoryHandle))
        {
            return nullptr;
        }

        auto InitBufferData = [&](void* mappedData) {
            if (mappedData != nullptr) {
                memcpy(mappedData, desc.InitialData, desc.SizeInBytes);
            }else{
                ThrowErrorMessage("BufferVulKan: Failed to map buffer memory");
            }
        };

        std::shared_ptr<BufferVulKan> buffer = std::make_shared<BufferVulKan>(bufferHandle, memoryHandle, desc, GetDevice());

        // Default heap with initial data: need to stage through an upload buffer
        if (desc.HeapType == BufferHeapType::Default && desc.InitialData != nullptr)
        {
            VkBuffer uploadBufferHandle = VK_NULL_HANDLE;
            VkDeviceMemory uploadMemoryHandle = VK_NULL_HANDLE;

            if (!CreateBufferAndMemory(
                device, physicalDevice,
                desc.SizeInBytes,
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                uploadBufferHandle, uploadMemoryHandle))
            {
                return nullptr;
            }

            // Map and copy initial data to upload heap
            void* pMapped = nullptr;
            if (vkMapMemory(device, uploadMemoryHandle, 0, desc.SizeInBytes, 0, &pMapped) != VK_SUCCESS)
            {
                ThrowErrorMessage("BufferVulKan: Failed to map upload buffer memory");
                vkFreeMemory(device, uploadMemoryHandle, nullptr);
                vkDestroyBuffer(device, uploadBufferHandle, nullptr);
                return nullptr;
            }
            InitBufferData(pMapped);
            vkUnmapMemory(device, uploadMemoryHandle);

            BufferDesc uploadDesc = desc;
            uploadDesc.HeapType = BufferHeapType::Upload;
            std::shared_ptr<BufferVulKan> uploadBuffer = std::make_shared<BufferVulKan>(
                uploadBufferHandle, uploadMemoryHandle, uploadDesc, GetDevice());

            // Use the copy queue to copy from upload to default heap
            auto cmdPool = CreateCommandPool(RHICmdType::Copy);
            auto cmdList = CreateCommandList(cmdPool);
            cmdList->BeginRecording();

            cmdList->CopyBufferRegion(
                buffer.get(),       // Target: Default heap buffer
                0,                   // Target offset
                uploadBuffer.get(), // Source: Upload heap buffer
                0,                   // Source offset
                desc.SizeInBytes      // Copy size
            );

            cmdList->EndRecording();

            // Execute and wait for the copy to finish
            GetBasicCommandQueue(RHICmdType::Copy)->ExecuteCommandLists({cmdList});
            GetBasicCommandQueue(RHICmdType::Copy)->WaitForGPU();

            // Upload buffer will be released automatically when it goes out of scope
            return buffer;
        }

#if RHI_ENABLE_DEBUG_INFO
        else if (desc.HeapType == BufferHeapType::Default && desc.InitialData == nullptr)
            ThrowErrorMessage("Creating Default heap buffer without InitialData");
#endif

        // Upload / Readback heap with initial data: map and copy directly
        if (desc.HeapType != BufferHeapType::Default && desc.InitialData != nullptr)
        {
            void* pMapped = nullptr;
            if (vkMapMemory(device, memoryHandle, 0, desc.SizeInBytes, 0, &pMapped) != VK_SUCCESS)
            {
                ThrowErrorMessage("BufferVulKan: Failed to map buffer memory for initial data");
            }
            else
            {
                InitBufferData(pMapped);
                vkUnmapMemory(device, memoryHandle);
            }
        }

        return buffer;
    }

    void DeviceVulKan::DeleteBuffer(std::shared_ptr<RHIBuffer>& buffer)
    {
        if (!buffer)
            return;

        // Descriptor slot recycling moves to the new allocator.

        // Release the buffer resource (BufferVulKan destructor handles vkDestroyBuffer/vkFreeMemory)
        buffer.reset();
    }

    std::shared_ptr<RHITexture> DeviceVulKan::CreateTexture(const TextureDesc& desc, RHIMemoryPool* pool)
    {
        // Pool-aware allocation is wired when texture creation moves to VMA.
        (void)pool;

        // Same contract as the D3D12 backend - any rule only one backend enforced would make the
        // same description work on one platform and fail on the other.
        ThrowIf(desc.Format == RHITextureFormat::Unknown, "TextureDesc.Format is Unknown");
        ThrowIf(desc.Width == 0 || desc.Height == 0, "TextureDesc.Width/Height must be non-zero");
        ThrowIf(desc.Usage == TextureUsage::None,
            "TextureDesc.Usage is empty; a texture no one can use is a description bug");

        const bool isDepthFormat    = IsDepthFormat(desc.Format);
        const bool wantsColorTarget = EnumHasAnyFlags(desc.Usage, TextureUsage::RenderTarget);
        const bool wantsDepthTarget = EnumHasAnyFlags(desc.Usage, TextureUsage::DepthStencil);

        ThrowIf(wantsColorTarget && wantsDepthTarget,
            "TextureDesc.Usage cannot request both RenderTarget and DepthStencil; the same resource cannot be both");
        ThrowIf(isDepthFormat && wantsColorTarget,
            "TextureDesc.Usage requests RenderTarget on a depth-stencil format");
        ThrowIf(!isDepthFormat && wantsDepthTarget,
            "TextureDesc.Usage requests DepthStencil on a color format");
        ThrowIf(isDepthFormat && EnumHasAnyFlags(desc.Usage, TextureUsage::UnorderedAccess),
            "TextureDesc.Usage requests UnorderedAccess on a depth-stencil format");
        ThrowIf(IsCompressedFormat(desc.Format) && (wantsColorTarget || wantsDepthTarget),
            "TextureDesc.Usage requests an attachment on a block-compressed format");

        const uint32_t depth       = desc.Depth == 0 ? 1 : desc.Depth;
        const uint32_t mipLevels   = desc.MipLevels == 0 ? 1 : desc.MipLevels;
        const uint32_t arrayLayers = desc.ArrayLayers == 0 ? 1 : desc.ArrayLayers;
        const uint32_t sampleCount = desc.SampleCount == 0 ? 1 : desc.SampleCount;

        ThrowIf(mipLevels > GetMaxTextureMipLevels(desc.Width, desc.Height),
            "TextureDesc.MipLevels exceeds what TextureDesc.Width/Height can hold");

        if (depth > 1)
        {
            ThrowIf(arrayLayers > 1, "TextureDesc.ArrayLayers must be 1 for a 3D texture");
            ThrowIf(wantsColorTarget || wantsDepthTarget,
                "TextureDesc.Usage requests an attachment on a 3D texture");
            ThrowIf(sampleCount > 1, "TextureDesc.SampleCount must be 1 for a 3D texture");
        }

        if (sampleCount > 1)
        {
            ThrowIf(mipLevels > 1, "TextureDesc.MipLevels must be 1 for a multisampled texture");
            ThrowIf(EnumHasAnyFlags(desc.Usage, TextureUsage::UnorderedAccess),
                "TextureDesc.Usage requests UnorderedAccess on a multisampled texture");
            ThrowIf(ToVkSampleCount(sampleCount) == VK_SAMPLE_COUNT_1_BIT,
                "TextureDesc.SampleCount is not a supported Vulkan sample count (1, 2, 4, 8, 16, 32, 64)");
        }

        const VkFormat format = ToVkFormat(desc.Format);
        ThrowIf(format == VK_FORMAT_UNDEFINED, "TextureDesc.Format has no Vulkan equivalent");

        const VkImageUsageFlags usage = ToVulkanImageUsageFlags(desc.Usage);
        ThrowIf(usage == 0, "TextureDesc.Usage maps to no Vulkan image usage bit");

        VkImageCreateInfo imageInfo{};
        imageInfo.sType             = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType         = depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        imageInfo.format            = format;
        imageInfo.extent            = {desc.Width, desc.Height, depth};
        imageInfo.mipLevels         = mipLevels;
        imageInfo.arrayLayers       = arrayLayers;
        imageInfo.samples           = ToVkSampleCount(sampleCount);
        imageInfo.tiling            = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage             = usage;
        imageInfo.sharingMode       = VK_SHARING_MODE_EXCLUSIVE;
        // Vulkan cannot create an image in any other layout. The state the caller declared is
        // honoured by the first ResourceBarrier, which starts from UNDEFINED on purpose.
        imageInfo.initialLayout     = VK_IMAGE_LAYOUT_UNDEFINED;

        VkDevice device = *GetDevice();
        VkPhysicalDevice physicalDevice = *GetPhysicalDevice();

        VkImage image = VK_NULL_HANDLE;
        if (vkCreateImage(device, &imageInfo, nullptr, &image) != VK_SUCCESS)
        {
            ThrowErrorMessage("TextureVulKan: Failed to create image");
            return nullptr;
        }

        VkMemoryRequirements memRequirements{};
        vkGetImageMemoryRequirements(device, image, &memRequirements);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        allocInfo.memoryTypeIndex = FindMemoryType(physicalDevice, memRequirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (vkAllocateMemory(device, &allocInfo, nullptr, &memory) != VK_SUCCESS)
        {
            ThrowErrorMessage("TextureVulKan: Failed to allocate image memory");
            vkDestroyImage(device, image, nullptr);
            return nullptr;
        }

        if (vkBindImageMemory(device, image, memory, 0) != VK_SUCCESS)
        {
            ThrowErrorMessage("TextureVulKan: Failed to bind image memory");
            vkFreeMemory(device, memory, nullptr);
            vkDestroyImage(device, image, nullptr);
            return nullptr;
        }

        // The image still sits in VK_IMAGE_LAYOUT_UNDEFINED, which nothing can attach or sample
        // from. Put it into the state the caller declared right here, so every later barrier can
        // take the declared states at face value and neither backend needs a first-use rule.
        InitializeImageLayoutsNow(*this, {image}, desc.Format, desc.InitialState);

        // Default config: this class owns the image and its memory, so its destructor releases both.
        TextureVulKan::VkTextureClassConfig config;
        return std::make_shared<TextureVulKan>(image, memory, format, desc, config, GetDevice());
    }

    void DeviceVulKan::DeleteTexture(std::shared_ptr<RHITexture>& texture)
    {
        if (!texture)
            return;

        // RHITexture carries no bindless handle yet, so there is no descriptor slot to release -
        // the view-creation path that will hand one out is still a stub. The destructor destroys
        // the VkImage before freeing its memory.
        texture.reset();
    }

    // =====================================================================

    BufferVulKan::~BufferVulKan()
    {
        if (m_MappedData)
        {
            Unmap();
        }

        // Must destroy the buffer FIRST (breaks its binding to device memory),
        // then free the underlying VkDeviceMemory. Otherwise Vulkan validation
        // reports VUID-vkFreeMemory-memory-00677 (memory still in use by buffer).
        if (m_Buffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(GetDevice(), m_Buffer, nullptr);
            m_Buffer = VK_NULL_HANDLE;
        }

        if (m_Memory != VK_NULL_HANDLE)
        {
            vkFreeMemory(GetDevice(), m_Memory, nullptr);
            m_Memory = VK_NULL_HANDLE;
        }
    }

    void* BufferVulKan::Map()
    {
        if (GetHeapType() != BufferHeapType::Default)
        {
            VkResult result = vkMapMemory(GetDevice(), m_Memory, 0, VK_WHOLE_SIZE, 0, &m_MappedData);
            if (result != VK_SUCCESS)
            {
                m_MappedData = nullptr;
                ThrowErrorMessage("BufferVulKan: Failed to map buffer memory");
                return nullptr;
            }
            if (GetHeapType() == BufferHeapType::Readback)
            {
                VkMappedMemoryRange range{};
                range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
                range.memory = m_Memory;
                range.size = VK_WHOLE_SIZE;
                
                // If the CPU needs to read data written by the GPU, cache coherency must be ensured.
                // In Vulkan, we must explicitly invalidate the CPU cache so it fetches the latest data from memory.
                if (vkInvalidateMappedMemoryRanges(GetDevice(), 1, &range) != VK_SUCCESS)
                {
                    Unmap();
                    ThrowErrorMessage("BufferVulKan: Failed to invalidate readback memory");
                    return nullptr;
                }
            }
            return m_MappedData;
        }

        ThrowErrorMessage("BufferVulKan: Cannot map default buffer");
        return nullptr;
    }

    void BufferVulKan::Unmap()
    {
        if (m_MappedData && GetHeapType() != BufferHeapType::Default)
        {
            vkUnmapMemory(GetDevice(), m_Memory);
            m_MappedData = nullptr;
        }
    }

    uint64_t BufferVulKan::GetGPUVirtualAddress() const
    {
        return 0;
    }

    TextureVulKan::~TextureVulKan()
    {
        // If the DeconstructingDestructionImages flag is set, we must destroy the VkImage first before freeing the VkDeviceMemory.
        // This is because Vulkan requires that the image be destroyed before its memory is freed,
        // otherwise it will trigger a validation error (VUID-vkFreeMemory-memory-00677).
        if(m_Config.DeconstructingDestructionImages){
            // Must destroy the image FIRST (breaks its binding to device memory),
            // then free the underlying VkDeviceMemory. Same VUID-vkFreeMemory-memory-00677.
            if (m_Image != VK_NULL_HANDLE)
            {
                vkDestroyImage(GetDevice(), m_Image, nullptr);
                m_Image = VK_NULL_HANDLE;
            }

            if (m_Memory != VK_NULL_HANDLE)
            {
                vkFreeMemory(GetDevice(), m_Memory, nullptr);
                m_Memory = VK_NULL_HANDLE;
            }
        }
    }

    uint64_t TextureVulKan::GetSize() const
    {
        return GetTextureSizeInBytes(GetDesc());
    }

    uint64_t ConstantBufferViewVulKan::GetGPUVirtualAddress() const
    {
        return m_Offset;
    }

    ShaderResourceViewVulKan::~ShaderResourceViewVulKan()
    {
        if (m_ImageView != VK_NULL_HANDLE)
        {
            vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
            m_ImageView = VK_NULL_HANDLE;
        }
    }

    uint64_t ShaderResourceViewVulKan::GetGPUVirtualAddress() const
    {
        if (m_Buffer != VK_NULL_HANDLE)
        {
            return m_Offset;
        }
        return (uint64_t)m_ImageView;
    }

    UnorderedAccessViewVulKan::~UnorderedAccessViewVulKan()
    {
        if (m_ImageView != VK_NULL_HANDLE)
        {
            vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
            m_ImageView = VK_NULL_HANDLE;
        }
    }

    uint64_t UnorderedAccessViewVulKan::GetGPUVirtualAddress() const
    {
        if (m_Buffer != VK_NULL_HANDLE)
        {
            return m_Offset;
        }
        return (uint64_t)m_ImageView;
    }

    RenderTargetViewVulKan::~RenderTargetViewVulKan()
    {
        vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
    }

    DepthStencilViewVulKan::~DepthStencilViewVulKan()
    {
        vkDestroyImageView(GetDevice(), m_ImageView, nullptr);
    }

    SamplerStateVulKan::~SamplerStateVulKan()
    {
        vkDestroySampler(GetDevice(), m_Sampler, nullptr);
    }
}
