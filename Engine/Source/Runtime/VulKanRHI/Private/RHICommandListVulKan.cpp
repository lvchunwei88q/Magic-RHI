#include "RHICommandListVulkan.h"
#include "CoreMinimal.h"
#include "RHIVulkan.h"

#define EXTRACT_VULKAN_COMMAND_BUFFERS(outBuffers, inCmdLists)                                          \
    do {                                                                                            \
        outBuffers.clear();                                                                         \
        outBuffers.reserve(inCmdLists.size());                                                      \
        for (const auto& _cmdList : inCmdLists)                                                     \
        {                                                                                           \
            CommandListVulkan* _vulkanCmdList = SafeCast<CommandListVulkan>(_cmdList.get());        \
            if (_vulkanCmdList)                                                                     \
            {                                                                                       \
                outBuffers.push_back(_vulkanCmdList->GetCommandBuffer());                           \
            }                                                                                       \
        }                                                                                           \
    } while (0)

#define MAKE_COMPUTE_COPY_SUBMIT_INFO(submitInfo, commandBuffers)                           \
    do {                                                                                    \
        submitInfo = {};                                                                    \
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;                                   \
        submitInfo.waitSemaphoreCount = 0;                                                  \
        submitInfo.pWaitSemaphores = nullptr;                                               \
        submitInfo.pWaitDstStageMask = nullptr;                                             \
        submitInfo.commandBufferCount = static_cast<uint32_t>((commandBuffers).size());     \
        submitInfo.pCommandBuffers = (commandBuffers).data();                               \
        submitInfo.signalSemaphoreCount = 0;                                                \
        submitInfo.pSignalSemaphores = nullptr;                                             \
    } while (0)

#define GET_TIMESTAMP_FREQUENCY(freqPtr, device)                                    \
    do {                                                                            \
        if (!(freqPtr)) return false;                                               \
        VkPhysicalDeviceProperties _props;                                          \
        vkGetPhysicalDeviceProperties((device), &_props);                           \
        if (_props.limits.timestampPeriod == 0.0f) return false;                    \
                                                                                    \
        /* Frequency = 1,000,000,000 / timestampPeriod */                           \
        *(freqPtr) = static_cast<uint64_t>(1e9 / _props.limits.timestampPeriod);    \
        return true;                                                                \
    } while (0)

namespace RHI
{
    namespace
    {
        uint32_t GetQueueFamilyIndex(const DeviceVulkan* device, RHICmdType type)
        {
            switch (type)
            {
            case RHICmdType::Graphics:  //Graphics queue family index
                return device->GetGraphicsQueueFamilyIndex();
            case RHICmdType::Compute:   //Compute queue family index
                return device->GetComputeQueueFamilyIndex();
            case RHICmdType::Copy:      //Copy queue family index
                return device->GetCopyQueueFamilyIndex();
            default:
#if RHI_ENABLE_DEBUG_INFO
                // Throw an exception if in debug mode
                ThrowErrorMessage("Invalid RHICmdType");
#endif
                return 0;
            }
        }
    }
    // ===========================================================================
    // Create command dispatcher
    std::shared_ptr<RHICommandPool> DeviceVulkan::CreateCommandPool(RHICmdType type)
    {
        // Fill create command pool info
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = GetQueueFamilyIndex(this, type);
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

        // Create command pool
        VkCommandPool commandPool;
        VkResult result = vkCreateCommandPool(m_Device, &poolInfo, nullptr, &commandPool);
        if (result != VK_SUCCESS)
            ThrowErrorMessage("Failed to create command pool");
        
        return std::make_shared<CommandPoolVulkan>(type, commandPool, &m_Device);
    }

    std::shared_ptr<RHICommandList> DeviceVulkan::CreateCommandList(std::shared_ptr<RHICommandPool>& pool)
    {
        CommandPoolVulkan* pPool = SafeCast<CommandPoolVulkan>(pool.get());
        if (pPool == nullptr) {
            ThrowErrorMessage("CommandPoolVulkan is nullptr");
            return nullptr;
        }
        RHICmdType type = pPool->GetCmdType();

        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = pPool->GetCommandPool();
        // Note, here we made a trade-off: we force all Cmds to use the main buffer, and only create one at a time.
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkCommandBuffer commandBuffer;
        VkResult result = vkAllocateCommandBuffers(m_Device, &allocInfo, &commandBuffer);
        if (result != VK_SUCCESS)
            ThrowErrorMessage("Failed to allocate command buffer");
        
        return std::make_shared<CommandListVulkan>(
            pPool,
            commandBuffer,
            vkCmdBeginRenderingKHR(),
            vkCmdEndRenderingKHR(),
            vkCmdSetPrimitiveTopologyEXT());
    }
    // ===========================================================================

    CommandPoolVulkan::~CommandPoolVulkan()
    {
        if (m_CommandPool != VK_NULL_HANDLE && m_Device && *m_Device != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(*m_Device, m_CommandPool, nullptr);
            m_CommandPool = VK_NULL_HANDLE;
        }
    }

    // reset command pool memory
    void CommandPoolVulkan::Reset() const
    {
        if (!m_Device)
        {
            ThrowErrorMessage("CommandPoolVulkan: Device is null");return;
        }
        VkResult result = vkResetCommandPool(*m_Device, m_CommandPool, 0);
        
        if (result != VK_SUCCESS)
            ThrowErrorMessage("Failed to reset command pool");
        
    }

    void CommandListVulkan::BeginRecording()
    {
        // Check if recording is already in progress
        if (m_pCommandPool->IsRecording()) 
            ThrowErrorMessage("CommandListVulkan: BeginRecording() was called multiple times, be careful not to use multithreading");
        // Set is recording to true
        m_pCommandPool->SetIsRecording(true);
        
        // Reset all local frame caches
        ResetFrameCaches();

        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        // A command buffer may be recorded once and submitted on many frames (static scenes), so
        // ONE_TIME_SUBMIT must not be set: it tells the driver the contents die after one submit and
        // lets it drop state that a later resubmission would still need.
        beginInfo.flags = 0;

        VkResult result = vkBeginCommandBuffer(m_CommandBuffer, &beginInfo);
        if (result != VK_SUCCESS)
            ThrowErrorMessage("Failed to begin recording command buffer");
    }

    void CommandListVulkan::EndRecording()
    {
        // If the user still hasn't finished rendering when they stop recording
        if (m_InProgressRendering)
            ThrowErrorMessage("CommandListVulkan: EndRecording() was called while a dynamic rendering scope is still open. Call EndRendering() before ending recording.");

        VkResult result = vkEndCommandBuffer(m_CommandBuffer);
        if (result != VK_SUCCESS)
            ThrowErrorMessage("Failed to end recording command buffer");
        // Set is recording to false
        m_pCommandPool->SetIsRecording(false);
    }

    void CommandListVulkan::ResetFrameCaches()
    {
        m_CurrentRenderTargets.clear();
        m_CurrentRenderArea = {};
        m_pCurrentGraphicsRS = nullptr;
        m_pCurrentComputeRS = nullptr;
    }

    // ============================================================ GraphicsCommandQueueVulkan

    void GraphicsCommandQueueVulkan::ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists)
    {
        if (cmdLists.empty())
            return;

        if (!m_FrameActive)
        {
            ThrowErrorMessage("[VulkanRHI] Graphics ExecuteCommandLists was called outside of an active frame. "
                              "Call BeginFrame() before submission and EndFrame() after the frame is done.");
        }

        // Adjust the number of render-complete semaphores
        uint32_t SwapChainBackBufferCount = m_Requirements.SwapChainBackBufferCount;
        if (m_RenderFinishedSemaphores.size() != SwapChainBackBufferCount)
        {
            m_RenderFinishedSemaphores.resize(SwapChainBackBufferCount);
            for (size_t i = 0; i < SwapChainBackBufferCount; ++i)
            {
                VkSemaphoreCreateInfo semaphoreInfo = {};
                semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
                VkResult result = vkCreateSemaphore(GetDevice(), &semaphoreInfo, nullptr, &m_RenderFinishedSemaphores[i]);
                if (result != VK_SUCCESS)
                {
                    ThrowErrorMessage("Failed to create render finished semaphore");
                }
            }
        }

        std::vector<VkCommandBuffer> commandBuffers;
        EXTRACT_VULKAN_COMMAND_BUFFERS(commandBuffers,cmdLists);

        // Create submit info
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

        // A graphics queue is also usable without a swap chain: off-screen work and every test that
        // only records barriers get here with no image-available semaphore and no back buffers to
        // signal. Submitting a null semaphore is not an error the driver reports - it hangs.
        const bool hasSwapChain = m_Requirements.SwapChain != VK_NULL_HANDLE
                               && m_Requirements.Semaphores.size() > 0
                               && m_Requirements.imageIndex < m_RenderFinishedSemaphores.size();

        // Get the next fence index for the current frame
        uint32_t nextFenceIndex = m_Requirements.nextFenceIndex ? *m_Requirements.nextFenceIndex : 0;

        // Set wait semaphore
        VkSemaphore vkImageAvailableSemaphore = (m_Requirements.Semaphores[nextFenceIndex]);
        VkSemaphore waitSemaphores[] = { vkImageAvailableSemaphore };
        VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
        submitInfo.waitSemaphoreCount = hasSwapChain ? 1u : 0u;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
		// Submit command buffer
        submitInfo.commandBufferCount = static_cast<uint32_t>(commandBuffers.size());
        submitInfo.pCommandBuffers = commandBuffers.data();

		// Set render completion semaphore
        VkSemaphore signalSemaphores[] = { hasSwapChain ? m_RenderFinishedSemaphores[m_Requirements.imageIndex] : VK_NULL_HANDLE };
        submitInfo.signalSemaphoreCount = hasSwapChain ? 1u : 0u;
        submitInfo.pSignalSemaphores = signalSemaphores;

        // Submit submit info
        VkResult result = vkQueueSubmit(m_Queue, 1, &submitInfo, m_inFlightFences[nextFenceIndex]);
        if (result != VK_SUCCESS) {
            // Error handling
            Core::ErrorCapture::Capture("Failed to signal timeline semaphore");
        }
        
    }

    void GraphicsCommandQueueVulkan::BeginFrame()
    {
        // Get the next fence index for the current frame
        uint32_t nextFenceIndex = m_Requirements.nextFenceIndex ? *m_Requirements.nextFenceIndex : 0;

        // Waiting for the previous frame to finish rendering
        vkWaitForFences (GetDevice(), 1, &m_inFlightFences[nextFenceIndex], VK_TRUE, UINT64_MAX);

        // Reset the render-complete fence from the previous frame
        vkResetFences(GetDevice(), 1, &m_inFlightFences[nextFenceIndex]);

        m_FrameActive = true;
    }

    void GraphicsCommandQueueVulkan::EndFrame()
    {
        // Advance the next-frame fence index. Off-screen/one-shot submissions have no swap-chain
        // index storage, so fence index 0 is reused and there is nothing to advance.
        if (m_Requirements.nextFenceIndex != nullptr)
        {
            uint32_t* nextFenceIndex = m_Requirements.nextFenceIndex;
            *nextFenceIndex = (*nextFenceIndex + 1) % MAX_FRAMES_IN_FLIGHT;
        }

        m_FrameActive = false;
    }

    void GraphicsCommandQueueVulkan::Present()
    {
        // Semaphore for getting the current SwapChain image index
        VkSemaphore RenderFinishedSemaphore[] = { m_RenderFinishedSemaphores[m_Requirements.imageIndex] };
        VkSwapchainKHR vkSwapChain = (m_Requirements.SwapChain);

        VkPresentInfoKHR presentInfo = {};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        // Set wait semaphore
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = RenderFinishedSemaphore;
        // Set up the swap chain, image index
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &vkSwapChain;
        presentInfo.pImageIndices = &m_Requirements.imageIndex;

        VkResult result = vkQueuePresentKHR(
            m_Queue,
            &presentInfo
        );

        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
        {
            if (result == VK_ERROR_OUT_OF_DATE_KHR)
                Core::WarningCapture::Capture("Swap chain out of date, rebuild required");
            else
                //Core::WarningCapture::Capture("Swap chain suboptimal, rebuild recommended")
            ;
        }
        else if (result != VK_SUCCESS)
        {
            ThrowErrorMessage("Failed to present swap chain image");
        }
    }

    void GraphicsCommandQueueVulkan::WaitForGPU()
    {
        VkResult result = vkQueueWaitIdle(GetQueue());
        if (result != VK_SUCCESS)
        {
            Core::ErrorCapture::Capture("[VulkanRHI] Graphics queue wait failed. VkResult: " + std::to_string(result));
        }
    }

    void GraphicsCommandQueueVulkan::SetGraphicsQueueRequirements(GraphicsQueueRequirements* Info) 
    {
        if(Info->GetType() != RHIType::Vulkan) {
            ThrowErrorMessage("GraphicsQueueRequirements is not of type GraphicsQueueRequirementsVulkan");
            return;
        }

        GraphicsQueueRequirementsVulkan * pInfo = SafeCast<GraphicsQueueRequirementsVulkan>(Info);
        if (pInfo == nullptr) {
            ThrowErrorMessage("GraphicsQueueRequirementsVulkan is nullptr");
            return;
        }

        // copy the requirements to the member variable
        m_Requirements = *pInfo;
    }

    void GraphicsCommandQueueVulkan::ResetCommandPoolMemory(const RHICommandPool* cmdPool)
    {
        if (!cmdPool)
        {
            ThrowErrorMessage("CommandQueueVulkan: cmdPool is null");return;
        }
        cmdPool->Reset();
    }

    bool GraphicsCommandQueueVulkan::GetTimestampFrequency(uint64_t* frequency)
    {
        GET_TIMESTAMP_FREQUENCY(frequency, GetPhysicalDevice());
    }

    uint64_t GraphicsCommandQueueVulkan::GetFrameIndex() const
    {
        return m_Requirements.imageIndex;
    }

    // ============================================================ ComputeCommandQueueVulkan

    void ComputeCommandQueueVulkan::WaitForGPU()
    {
        VkResult result = vkWaitForFences(GetDevice(), 1, &m_ComputeFence, VK_TRUE, UINT64_MAX);
        if (result != VK_SUCCESS)
        {
            Core::ErrorCapture::Capture("[VulkanRHI] Compute queue wait failed. VkResult: " + std::to_string(result));
        }
    }

    void ComputeCommandQueueVulkan::ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists)
    {
        if (cmdLists.empty())
            return;

        std::vector<VkCommandBuffer> commandBuffers;
        EXTRACT_VULKAN_COMMAND_BUFFERS(commandBuffers,cmdLists);

        // Reset the fence status.
        vkResetFences(GetDevice(), 1, &m_ComputeFence);

        // Create submit info
        VkSubmitInfo submitInfo{};
        MAKE_COMPUTE_COPY_SUBMIT_INFO(submitInfo,commandBuffers);

        // Submit submit info
        VkResult result = vkQueueSubmit(m_Queue, 1, &submitInfo, m_ComputeFence);
        if (result != VK_SUCCESS) {
            // Error handling
            Core::ErrorCapture::Capture("Failed to signal timeline semaphore");
        }
    }

    bool ComputeCommandQueueVulkan::GetTimestampFrequency(uint64_t* frequency)
    {
        GET_TIMESTAMP_FREQUENCY(frequency, GetPhysicalDevice());
    }

    // ============================================================ CopyCommandQueueVulkan
    
    void CopyCommandQueueVulkan::WaitForGPU()
    {
        VkResult result = vkWaitForFences(GetDevice(), 1, &m_CopyFence, VK_TRUE, UINT64_MAX);
        if (result != VK_SUCCESS)
        {
            Core::ErrorCapture::Capture("[VulkanRHI] Copy queue wait failed. VkResult: " + std::to_string(result));
        }
    }

    void CopyCommandQueueVulkan::ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists)
    {
        if (cmdLists.empty())
            return;

        std::vector<VkCommandBuffer> commandBuffers;
        EXTRACT_VULKAN_COMMAND_BUFFERS(commandBuffers,cmdLists);

        // Reset the fence status.
        vkResetFences(GetDevice(), 1, &m_CopyFence);

        // Create submit info
        VkSubmitInfo submitInfo{};
        MAKE_COMPUTE_COPY_SUBMIT_INFO(submitInfo,commandBuffers);

        // Submit submit info
        VkResult result = vkQueueSubmit(m_Queue, 1, &submitInfo, m_CopyFence);
        if (result != VK_SUCCESS) {
            // Error handling
            Core::ErrorCapture::Capture("Failed to signal timeline semaphore");
        }
    }

    bool CopyCommandQueueVulkan::GetTimestampFrequency(uint64_t* frequency)
    {
        GET_TIMESTAMP_FREQUENCY(frequency, GetPhysicalDevice());
    }
}
