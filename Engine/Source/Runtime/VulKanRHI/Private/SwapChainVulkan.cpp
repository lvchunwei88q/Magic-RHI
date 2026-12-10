#include <Common/Checker.h>
#include <Common/RHIConfig.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include "RHICommandListVulKan.h"
#include "RHIVulKan.h"
#include "VulkanStateConversion.h"

#undef max
#undef min

namespace RHI
{
    namespace
    {
        VkFormat SwapChainFormat_Vulkan = VK_FORMAT_B8G8R8A8_SRGB; // Use sRGB format for correct color space
        VkColorSpaceKHR SwapChainColorSpace_Vulkan = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR; // Use sRGB format for correct color space
        RHITextureFormat SwapChainFormat_RHI = RHITextureFormat::B8G8R8A8_SRGB; // Use sRGB format for correct color space
    }

    SwapChainVulKan::SwapChainVulKan()
    {
    }

    SwapChainVulKan::~SwapChainVulKan()
    {
        Shutdown();
    }

    // =========================================================================== Interface
    VkDevice SwapChainVulKan::GetDevice() const
    {
        if (m_pRHI->GetDevice() == nullptr)
        {
            ThrowErrorMessage("Vulkan device not created");
            return VK_NULL_HANDLE;
        }
        return *m_pRHI->GetDevice();
    }

    VkPhysicalDevice SwapChainVulKan::GetPhysicalDevice() const
    {
        if (m_pRHI->GetPhysicalDevice() == nullptr)
        {
            ThrowErrorMessage("Vulkan physical device not created");
            return VK_NULL_HANDLE;
        }
        return *m_pRHI->GetPhysicalDevice();
    }

    VkSurfaceKHR SwapChainVulKan::GetVulkanWindowSurface() const
    {
        if (m_pRHI->GetVulkanWindowSSurface() == nullptr)
        {
            ThrowErrorMessage("Vulkan surface not created");
            return VK_NULL_HANDLE;
        }
        return *m_pRHI->GetVulkanWindowSSurface();
    }

    // ===========================================================================

    bool SwapChainVulKan::CreateVulkanWindowSurface(NativeWindowHandle windowHandle)
    {
        return m_pRHI->CreateVulkanWindowSurface(windowHandle);
    }

    bool SwapChainVulKan::Initialize(Device* device, const SwapChainDesc& desc)
    {
        // Ensure the device is a valid Vulkan device
        m_pRHI = SafeCast<DeviceVulKan>(device);
        if (!m_pRHI)
        {
            ThrowErrorMessage("Invalid Vulkan device");
            return false;
        }

        // Create Vulkan window surface
        if (!CreateVulkanWindowSurface(desc.WindowHandle))
        {
            ThrowErrorMessage("Failed to create Vulkan window surface");
            return false;
        }

        m_desc = desc;
        if (!VkCreateSwapChain())
        {
            ThrowErrorMessage("Failed to create swap chain");
            return false;
        }

        if (!VkCreateRenderTargetViews())
        {
            ThrowErrorMessage("Failed to create render target views");
            return false;
        }

        if (!VkCreateSyncObjects())
        {
            ThrowErrorMessage("Failed to create sync objects");
            return false;
        }

        if (!VkCreateTransitionCommandPool())
        {
            ThrowErrorMessage("Failed to create image transition command pool");
            return false;
        }

        if (!VkEnsureTransitionCommandBuffers(static_cast<uint32_t>(m_pBackBuffers.size())))
        {
            ThrowErrorMessage("Failed to create image transition objects");
            return false;
        }

        m_Initialization = InitialState::Initialize;
        return true;
    }

    void SwapChainVulKan::Shutdown()
    {
        m_Initialization = InitialState::Shutdown;

        // Destroy the command pool and buffers before destroying the swap chain
        VkDestroyTransitionCommandBuffers();

        if (m_ImageLayoutReadySemaphore != VK_NULL_HANDLE)
        {
            vkDestroySemaphore(GetDevice(), m_ImageLayoutReadySemaphore, nullptr);
            m_ImageLayoutReadySemaphore = VK_NULL_HANDLE;
        }

        if (m_ImageAvailableSemaphore != VK_NULL_HANDLE)
        {
            vkDestroySemaphore(GetDevice(), m_ImageAvailableSemaphore, nullptr);
            m_ImageAvailableSemaphore = VK_NULL_HANDLE;
        }

        // First clear the RTV, let the image memory be handled by the swap chain, and make sure to clear the RTV before deleting the swap chain.
        m_pRenderTargetViews.clear();
        // Reset
        m_pBackBuffers.clear();

        if (m_SwapChain != VK_NULL_HANDLE)
        {
            vkDestroySwapchainKHR(GetDevice(), m_SwapChain, nullptr);
            m_SwapChain = VK_NULL_HANDLE;
        }

        Core::InfoCapture::Capture("[VulkanRHI] Swap chain shutdown complete");
    }

    bool SwapChainVulKan::IsValid() const
    {
        return m_SwapChain != VK_NULL_HANDLE && m_Initialization == InitialState::Initialize;
    }

    uint32_t SwapChainVulKan::AcquireNextImage()
    {
        VkResult result = vkAcquireNextImageKHR(
            GetDevice(),
            m_SwapChain,
            UINT64_MAX,
            m_ImageAvailableSemaphore,
            VK_NULL_HANDLE,
            &m_AvailableSwapChainImageIndex
        );

        if (result == VK_ERROR_OUT_OF_DATE_KHR)
        {
            Resize(m_desc.Width, m_desc.Height);
            result = vkAcquireNextImageKHR(
                GetDevice(),
                m_SwapChain,
                UINT64_MAX,
                m_ImageAvailableSemaphore,
                VK_NULL_HANDLE,
                &m_AvailableSwapChainImageIndex
            );
        }
        else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
        {
            ThrowErrorMessage("Failed to acquire swap chain image");
            return UINT32_MAX;
        }

        // The image belongs to us now, so this is the earliest legal moment to move it out of
        // UNDEFINED - and the last moment before the caller records anything against it.
        if (!InitializeImageLayoutAfterAcquire(m_AvailableSwapChainImageIndex))
            return UINT32_MAX;

        // return the Vulkan texture's image index
        return m_AvailableSwapChainImageIndex;
    }

    void SwapChainVulKan::Resize(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
            return;
        // Wait for all commands to finish
        vkDeviceWaitIdle(GetDevice());

        m_desc.Width = width;
        m_desc.Height = height;

        // First clear the RTV, let the image memory be handled by the swap chain, and make sure to clear the RTV before deleting the swap chain.
        m_pRenderTargetViews.clear();
        // Reset
        m_pBackBuffers.clear();

        if (m_SwapChain != VK_NULL_HANDLE)
        {
            vkDestroySwapchainKHR(GetDevice(), m_SwapChain, nullptr);
            m_SwapChain = VK_NULL_HANDLE;
        }

        if (!VkCreateSwapChain())
        {
            ThrowErrorMessage("Failed to create swap chain");
            return;
        }

        if (!VkCreateRenderTargetViews())
        {
            ThrowErrorMessage("Failed to create render target views");
            return;
        }

        if (!VkEnsureTransitionCommandBuffers(static_cast<uint32_t>(m_pBackBuffers.size())))
        {
            ThrowErrorMessage("Failed to create image transition objects");
            return;
        }
    }

    RHIRenderTargetView* SwapChainVulKan::GetRenderTargetView(uint32_t index) const
    {
        if (index >= m_pRenderTargetViews.size())
            return nullptr;
        return m_pRenderTargetViews[index].get();
    }

    RHITextureFormat SwapChainVulKan::GetRenderTargetFormat() const
    {
        // Return the RHI texture format corresponding to the swap chain format
        return SwapChainFormat_RHI;
    }

    RHITexture* SwapChainVulKan::GetBackBuffer(uint32_t index) const
    {
        if (index >= m_pBackBuffers.size())
            return nullptr;
        return m_pBackBuffers[index].get();
    }

    std::unique_ptr<GraphicsQueueRequirements> SwapChainVulKan::GetGraphicsQueueRequirements() const 
    {
        auto Requirements = std::make_unique<GraphicsQueueRequirementsVulKan>();
        Requirements->imageIndex = m_AvailableSwapChainImageIndex;
        Requirements->SwapChain = m_SwapChain;
        // The frame waits on the layout transition's signal, not on the acquire semaphore: the
        // transition submit already consumed that one, and a binary semaphore is waited only once.
        Requirements->Semaphore = m_ImageLayoutReadySemaphore;
        Requirements->SwapChainBackBufferCount = (uint32_t)m_pBackBuffers.size();
        Requirements->VSync = m_desc.VSync;
        return Requirements;
    }

    bool SwapChainVulKan::VkCreateSwapChain()
    {
        // Next, let's set up a safe and efficient configuration
        VkSurfaceCapabilitiesKHR capabilities;
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(GetPhysicalDevice(), GetVulkanWindowSurface(), &capabilities);

        // Get surface formats list
        std::vector<VkSurfaceFormatKHR> formats;
        uint32_t formatCount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(GetPhysicalDevice(), GetVulkanWindowSurface(), &formatCount, nullptr);
        if (formatCount > 0)
        {
            formats.resize(formatCount);
            vkGetPhysicalDeviceSurfaceFormatsKHR(GetPhysicalDevice(), GetVulkanWindowSurface(), &formatCount, formats.data());
        }

        // Get present modes list
        std::vector<VkPresentModeKHR> presentModes;
        uint32_t presentModeCount = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(GetPhysicalDevice(), GetVulkanWindowSurface(), &presentModeCount, nullptr);
        if (presentModeCount > 0)
        {
            presentModes.resize(presentModeCount);
            vkGetPhysicalDeviceSurfacePresentModesKHR(GetPhysicalDevice(), GetVulkanWindowSurface(), &presentModeCount, presentModes.data());
        }

        VkSurfaceFormatKHR surfaceFormat = ChooseSwapSurfaceFormat(formats);
        VkPresentModeKHR presentMode = ChooseSwapPresentMode(presentModes);
        VkExtent2D extent = ChooseSwapExtent(capabilities);

        m_SwapChainFormat = surfaceFormat.format;
        m_SwapChainExtent = extent;

        // Logged because "VSync off but we still ended up on FIFO" is otherwise invisible.
        const char* PresentModeName = presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "IMMEDIATE"
            : (presentMode == VK_PRESENT_MODE_MAILBOX_KHR ? "MAILBOX" : "FIFO");
        Core::InfoCapture::Capture(std::string("SwapChainVulKan: present mode ") + PresentModeName);

        uint32_t imageCount = capabilities.minImageCount + 1;

        // MAILBOX needs a third image to have something to replace; with two it behaves like FIFO.
        if (presentMode == VK_PRESENT_MODE_MAILBOX_KHR)
        {
            imageCount = std::max(imageCount, 3u);
        }

        // 0 means "no limit"; otherwise the surface is the cap and we must not ask for more.
        if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount)
        {
            imageCount = capabilities.maxImageCount;
        }

        VkSwapchainCreateInfoKHR createInfo = {};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.flags = 0;
        createInfo.surface = GetVulkanWindowSurface();
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = surfaceFormat.format;
        createInfo.imageColorSpace = surfaceFormat.colorSpace;
        createInfo.imageExtent = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

        uint32_t graphicsQueueFamilyIndex = m_pRHI->GetGraphicsQueueFamilyIndex();
        uint32_t computeQueueFamilyIndex = m_pRHI->GetComputeQueueFamilyIndex();
        uint32_t queueFamilyIndices[] = { graphicsQueueFamilyIndex, computeQueueFamilyIndex };

        // Check if they are the same queue use queue family index
        if (graphicsQueueFamilyIndex != computeQueueFamilyIndex)
        {
            createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            createInfo.queueFamilyIndexCount = 2;
            createInfo.pQueueFamilyIndices = queueFamilyIndices;
        }
        else
        {
            createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
            createInfo.queueFamilyIndexCount = 0;
            createInfo.pQueueFamilyIndices = nullptr;
        }

        createInfo.preTransform = capabilities.currentTransform;
        createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        createInfo.presentMode = presentMode;
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = VK_NULL_HANDLE;

        VkResult result = vkCreateSwapchainKHR(GetDevice(), &createInfo, nullptr, &m_SwapChain);
        if (result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to create Vulkan swap chain");
            return false;
        }

        // The images in the swapchain are automatically managed by the Vulkan driver, so you don't need to, and actually shouldn't, call vkAllocateMemory to allocate their memory yourself.
        std::vector<VkImage> images;
        vkGetSwapchainImagesKHR(GetDevice(), m_SwapChain, &imageCount, nullptr);
        m_pBackBuffers.resize(imageCount);
        images.resize(imageCount);
        vkGetSwapchainImagesKHR(GetDevice(), m_SwapChain, &imageCount, images.data());

        // Logged because the count is the driver's choice, not ours: per-image resources must be
        // sized from GetBackBufferCount() rather than from RHI_MULTI_BUFFERING.
        Core::InfoCapture::Capture("SwapChainVulKan: " + std::to_string(imageCount) + " images");

        m_pBackBuffers.resize(imageCount);
        for (size_t i = 0; i < imageCount; ++i)
        {   
            auto& image = images[i];
            TextureDesc desc = {};
            desc.Format = SwapChainFormat_RHI;
            desc.Width = m_SwapChainExtent.width;
            desc.Height = m_SwapChainExtent.height;
            desc.MipLevels = 1;
            desc.ArrayLayers = 1;
            desc.SampleCount = VK_SAMPLE_COUNT_1_BIT;
            // Metadata only - the swap chain owns this image - but kept accurate so a caller that
            // queries the back buffer sees the same picture on both backends.
            desc.Usage = TextureUsage::RenderTarget | TextureUsage::CopySource;
            desc.InitialState = RHIResourceState::RenderTarget;
            TextureVulKan::VkTextureClassConfig config;
            // Set to false to indicate that the TextureVulKan class should not destroy the VkImage when it is destructed,
            // as the swap chain manages the image memory.
            config.DeconstructingDestructionImages = false; 
            m_pBackBuffers[i] = std::make_unique<TextureVulKan>(image,VK_NULL_HANDLE,m_SwapChainFormat,desc,config,m_pRHI->GetDevice());
        }

        // Acquire hands the application an image in PRESENT_SRC_KHR, so that is where every back
        // buffer has to start. It cannot be done here though - see InitializeImageLayoutAfterAcquire,
        // which runs as soon as the image is actually ours.

        return true;
    }

    bool SwapChainVulKan::VkCreateRenderTargetViews()
    {
        // Create render target views
        m_pRenderTargetViews.resize(m_pBackBuffers.size());
        std::vector<VkImageView> imageViews;
        imageViews.resize(m_pBackBuffers.size());

        for (size_t i = 0; i < m_pBackBuffers.size(); ++i)
        {
            // Create render target view
            TextureVulKan* texture = SafeCast<TextureVulKan>(m_pBackBuffers[i].get());
            if (texture == nullptr)
            {
                ThrowErrorMessage("Failed to cast texture");
                return false;
            }

            VkImageViewCreateInfo viewInfo = {};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = texture->GetImage();
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = m_SwapChainFormat;
            viewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            viewInfo.subresourceRange.baseMipLevel = 0;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.baseArrayLayer = 0;
            viewInfo.subresourceRange.layerCount = 1;

            VkResult result = vkCreateImageView(GetDevice(), &viewInfo, nullptr, &imageViews[i]);
            if (result != VK_SUCCESS)
            {
                ThrowErrorMessage("Failed to create render target view");
                return false;
            }
        }

        for (size_t i = 0; i < m_pRenderTargetViews.size(); ++i)
            m_pRenderTargetViews[i] = std::make_unique<RenderTargetViewVulKan>(
                imageViews[i],
                m_pBackBuffers[i]->GetWidth(),
                m_pBackBuffers[i]->GetHeight(),
                m_pRHI->GetDevice(),
                true); // swap chain back buffer: contents are undefined after acquire
        return true;
    }

    bool SwapChainVulKan::VkCreateSyncObjects()
    {
        // Semaphore creation info
        VkSemaphoreCreateInfo semaphoreInfo = {};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        // Fence creation info
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        VkResult result = vkCreateSemaphore(GetDevice(), &semaphoreInfo, nullptr, &m_ImageAvailableSemaphore);
        if (result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to create image available semaphore");
            return false;
        }

        // Signaled by the layout transition submit and waited by the frame submit. Nothing about it
        // depends on the swap chain's images, so it lives exactly as long as the swap chain does.
        result = vkCreateSemaphore(GetDevice(), &semaphoreInfo, nullptr, &m_ImageLayoutReadySemaphore);
        if (result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to create image layout ready semaphore");
            return false;
        }

        return true;
    }

    bool SwapChainVulKan::VkCreateTransitionCommandPool()
    {
        ThrowIf(m_TransitionCommandPool != VK_NULL_HANDLE,
            "VkCreateTransitionCommandPool is called twice; the pool is created once per swap chain");

        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = m_pRHI->GetGraphicsQueueFamilyIndex();
        // Per buffer reset: every acquire re-records the transition into the same command buffer.
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        if (vkCreateCommandPool(GetDevice(), &poolInfo, nullptr, &m_TransitionCommandPool) != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to create image transition command pool");
            return false;
        }

        return true;
    }

    bool SwapChainVulKan::VkEnsureTransitionCommandBuffers(uint32_t count)
    {
        if (count == 0)
            return true;

        // Asserted, not created here: the pool is a swap chain lifetime object, and letting this
        // function create it on demand is what made the resize path look like it rebuilt things.
        ThrowIf(m_TransitionCommandPool == VK_NULL_HANDLE,
            "VkEnsureTransitionCommandBuffers requires the transition command pool to exist");

        if (m_TransitionCommandBuffers.size() >= count)
            return true;

        // Grown, never shrunk: truncating the vector would leave command buffers owned by the pool
        // but untracked, and a few idle surplus buffers cost nothing.
        const size_t previousCount = m_TransitionCommandBuffers.size();
        m_TransitionCommandBuffers.resize(count);

        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = m_TransitionCommandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = static_cast<uint32_t>(count - previousCount);
        if (vkAllocateCommandBuffers(GetDevice(), &allocInfo,
                m_TransitionCommandBuffers.data() + previousCount) != VK_SUCCESS)
        {
            m_TransitionCommandBuffers.resize(previousCount);
            ThrowErrorMessage("Failed to allocate image transition command buffers");
            return false;
        }

        return true;
    }

    void SwapChainVulKan::VkDestroyTransitionCommandBuffers()
    {
        if (m_TransitionCommandPool != VK_NULL_HANDLE)
        {
            // Destroying the pool also frees the command buffers allocated from it.
            vkDestroyCommandPool(GetDevice(), m_TransitionCommandPool, nullptr);
            m_TransitionCommandPool = VK_NULL_HANDLE;
        }
        m_TransitionCommandBuffers.clear();
    }

    bool SwapChainVulKan::InitializeImageLayoutAfterAcquire(uint32_t imageIndex)
    {
        if (imageIndex >= m_TransitionCommandBuffers.size() || imageIndex >= m_pBackBuffers.size())
        {
            ThrowErrorMessage("Acquired image index is out of range for the layout transition");
            return false;
        }

        TextureVulKan* pTexture = SafeCast<TextureVulKan>(m_pBackBuffers[imageIndex].get());
        ThrowIf(pTexture == nullptr, "Swap chain back buffer is not a Vulkan texture");

        VkCommandBuffer commandBuffer = m_TransitionCommandBuffers[imageIndex];

        if (vkResetCommandBuffer(commandBuffer, 0) != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to reset the image transition command buffer");
            return false;
        }

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to begin the image transition command buffer");
            return false;
        }

        RecordInitializeImageLayout(commandBuffer, pTexture->GetImage(),
            GetImageAspectMask(SwapChainFormat_RHI), RHIResourceState::Present);

        if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to end the image transition command buffer");
            return false;
        }

        auto* pGraphicsQueue = SafeCast<GraphicsCommandQueueVulKan>(m_pRHI->GetFrameCommandQueue());
        ThrowIf(pGraphicsQueue == nullptr, "Swap chain needs the graphics queue for the layout transition");

        VkSemaphore waitSemaphores[] = { m_ImageAvailableSemaphore };
        VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT };
        VkSemaphore signalSemaphores[] = { m_ImageLayoutReadySemaphore };

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;

        if (vkQueueSubmit(pGraphicsQueue->GetQueue(), 1, &submitInfo, VK_NULL_HANDLE) != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to submit the image layout transition");
            return false;
        }

        return true;
    }

    VkSurfaceFormatKHR SwapChainVulKan::ChooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats)
    {
        if (availableFormats.empty())
        {
            return { SwapChainFormat_Vulkan, SwapChainColorSpace_Vulkan };
        }

        // Prefer VK_FORMAT_B8G8R8A8_UNORM with VK_COLOR_SPACE_SRGB_NONLINEAR_KHR for correct color space
        for (const auto& availableFormat : availableFormats)
        {
            if (availableFormat.format == SwapChainFormat_Vulkan &&
                availableFormat.colorSpace == SwapChainColorSpace_Vulkan)
            {
                return availableFormat;
            }
        }

        // If not, return the first available one
        return availableFormats[0];
    }

    VkPresentModeKHR SwapChainVulKan::ChooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes)
    {
        // VSync asks for "wait for the vertical blank", and FIFO is exactly that. Everything else is
        // only considered when the caller opted out.
        if (m_desc.VSync)
        {
            return VK_PRESENT_MODE_FIFO_KHR;
        }

        if (availablePresentModes.empty())
        {
            return VK_PRESENT_MODE_FIFO_KHR;
        }

        // IMMEDIATE tears but never blocks, which is the closest thing to DXGI tearing; MAILBOX keeps
        // the picture whole but drops the frame it replaces.
        for (const auto& availablePresentMode : availablePresentModes)
        {
            if (availablePresentMode == VK_PRESENT_MODE_IMMEDIATE_KHR)
            {
                return availablePresentMode;
            }
        }

        for (const auto& availablePresentMode : availablePresentModes)
        {
            if (availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR)
            {
                return availablePresentMode;
            }
        }

        Core::WarningCapture::Capture("SwapChainVulKan: VSync is off but the surface offers neither IMMEDIATE nor MAILBOX, falling back to FIFO");
        return VK_PRESENT_MODE_FIFO_KHR;
    }

    VkExtent2D SwapChainVulKan::ChooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities)
    {
        if (capabilities.currentExtent.width != UINT32_MAX)
        {
            return capabilities.currentExtent;
        }

        VkExtent2D actualExtent = {
            static_cast<uint32_t>(m_desc.Width),
            static_cast<uint32_t>(m_desc.Height)
        };

        actualExtent.width = std::clamp(actualExtent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        actualExtent.height = std::clamp(actualExtent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);

        return actualExtent;
    }
}
