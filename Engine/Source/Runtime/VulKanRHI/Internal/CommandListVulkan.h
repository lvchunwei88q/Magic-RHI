#pragma once
#include <CoreMinimal.h>
#include <array>

#include <vulkan/vulkan.h>
#include <Common/Checker.h>
#include <Common/RHIConfig.h>
#include <RHICommandList.h>
#include "ResourceVulkan.h"
#include "RootSignatureVulkan.h"
#include "PipelineStateVulkan.h"
#include "DeviceVulkan.h"

#define DEFINE_QUEUE_DEVICE_GETTERS(Device,m_PhysicalDevice,m_Queue)    \
    const VkDevice GetDevice() const {                                  \
        if (!m_Device) {                                                \
            ThrowErrorMessage("Queue: Device is null");                 \
            return VK_NULL_HANDLE;                                      \
        }                                                               \
        return *m_Device;                                               \
    }                                                                   \
    const VkPhysicalDevice GetPhysicalDevice() const {                  \
        if (!m_PhysicalDevice) {                                        \
            ThrowErrorMessage("Queue: PhysicalDevice is null");         \
            return VK_NULL_HANDLE;                                      \
        }                                                               \
        return *m_PhysicalDevice;                                       \
    }                                                                   \
    const VkQueue GetQueue() const { return m_Queue; }

namespace RHI
{
    class CommandPoolVulkan : public RHICommandPool
    {
    public:
        CommandPoolVulkan(RHICmdType type, VkCommandPool commandPool, const VkDevice* device)
            : RHICommandPool(type)
            , m_Device(device)
            , m_CommandPool(commandPool) {}
        virtual ~CommandPoolVulkan();

        VkCommandPool GetCommandPool() const { return m_CommandPool; }
        // reset command pool memory
        virtual void Reset() const override;

    private:
        VkCommandPool m_CommandPool;
        const VkDevice* m_Device = nullptr;
    };

    class CommandListVulkan : public RHICommandList
    {
    public:
        CommandListVulkan(
            RHICommandPoolPtr pCommandPool,
            VkCommandBuffer commandBuffer,
            PFN_vkCmdBeginRenderingKHR beginRendering,
            PFN_vkCmdEndRenderingKHR endRendering,
            PFN_vkCmdSetPrimitiveTopologyEXT setPrimitiveTopology = nullptr)
            : RHICommandList(pCommandPool)
            , m_CommandBuffer(commandBuffer)
            , m_pfnCmdBeginRenderingKHR(beginRendering)
            , m_pfnCmdEndRenderingKHR(endRendering)
            , m_pfnCmdSetPrimitiveTopologyEXT(setPrimitiveTopology) {}
        ~CommandListVulkan() override = default;

        void BeginRecording() override;
        void EndRecording() override;

        // Input assembler
        virtual void IASetPrimitiveTopology(RHIPrimitiveTopology topology, uint32_t controlPointCount = 1) override;
        virtual void IASetVertexBuffers(uint32_t startSlot, uint32_t numBuffers, RHIBuffer* const* ppBuffers, const uint64_t* pOffsets = nullptr) override;
        virtual void IASetIndexBuffer(RHIBuffer* pIndexBuffer, RHIIndexFormat format, uint64_t offset = 0) override;

        // Rasterizer
        virtual void RSSetViewports(uint32_t numViewports, const RHIViewport* pViewports) override;
        virtual void RSSetScissorRects(uint32_t numRects, const RHIRect* pRects) override;
        
        // Output merger state
        virtual void BeginRendering(const RHIRenderingDesc& desc) override;
        virtual void EndRendering() override;

        // Draw
        virtual void Draw(uint32_t vertexCount, uint32_t startVertexLocation) override;
        virtual void DrawIndexed(uint32_t indexCount, uint32_t startIndexLocation, int32_t baseVertexLocation) override;
        virtual void DrawInstanced(uint32_t vertexCountPerInstance, uint32_t instanceCount, uint32_t startVertexLocation, uint32_t startInstanceLocation) override;
        virtual void DrawIndexedInstanced(uint32_t indexCountPerInstance, uint32_t instanceCount, uint32_t startIndexLocation, int32_t baseVertexLocation, uint32_t startInstanceLocation) override;
        virtual void Dispatch(uint32_t threadGroupCountX, uint32_t threadGroupCountY, uint32_t threadGroupCountZ) override;

        // Clear
        virtual void ClearRenderTargetView(class RHIRenderTargetView* pView, const float* colorRGBA) override;
        virtual void ClearDepthStencilView(class RHIDepthStencilView* pView, RHIClearFlags clearFlags, float depth, uint8_t stencil) override;

        // Resource operation
        virtual void CopyBufferToBuffer(RHIBuffer* pDstBuffer, RHIBuffer* pSrcBuffer) override;
        virtual void CopyBufferToTexture(RHITexture* pDstTexture, RHIBuffer* pSrcBuffer, const RHITextureCopyDesc& desc) override;
        virtual void CopyTextureToBuffer(RHIBuffer* pDstBuffer, RHITexture* pSrcTexture, const RHITextureCopyDesc& desc) override;
        virtual void CopyTextureToTexture(RHITexture* pDstTexture, RHITexture* pSrcTexture) override;
        virtual void CopyBufferRegion(RHIBuffer* pDstBuffer, uint64_t dstOffset, RHIBuffer* pSrcBuffer, uint64_t srcOffset, uint64_t numBytes) override;

        // Resource barrier
        virtual void ResourceBarrier(uint32_t numBarriers, const BarrierDesc* pBarriers) override;

        // Root signature set
        virtual void SetGraphicsRootSignature(RHIRootSignature* pRootSignature) override;
        virtual void SetComputeRootSignature(RHIRootSignature* pRootSignature) override;

        // Descriptor heap set
        virtual void SetDescriptorHeap(RHIDescriptorHeap* pDescriptorHeap) override;

        // Pipeline state set
        virtual void SetPipelineState(RHIPipelineState* pPipelineState, PipelineStateType stateType) override;

        // Graphics pipeline binding
        virtual void SetGraphicsRootDescriptorTable(uint32_t rootParameterIndex, RHIDescriptorHeap* pDescriptorHeap, uint32_t offsetInDescriptorsFromTableStart) override;
        virtual void SetGraphicsRootConstantBufferView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        virtual void SetGraphicsRootShaderResourceView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        virtual void SetGraphicsRootUnorderedAccessView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        // The last parameter is to set the offset of your data in the target buffer
        virtual void SetGraphicsRoot32BitConstant(uint32_t rootParameterIndex, uint32_t value, uint32_t destOffsetIn32BitValues) override;
        virtual void SetGraphicsRoot32BitConstants(uint32_t rootParameterIndex, uint32_t num32BitValues, const void* pSrcData, uint32_t destOffsetIn32BitValues) override;

        // Compute pipeline binding
        virtual void SetComputeRootDescriptorTable(uint32_t rootParameterIndex, RHIDescriptorHeap* pDescriptorHeap, uint32_t offsetInDescriptorsFromTableStart) override;
        virtual void SetComputeRootConstantBufferView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        virtual void SetComputeRootShaderResourceView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        virtual void SetComputeRootUnorderedAccessView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        // The last parameter is to set the offset of your data in the target buffer
        virtual void SetComputeRoot32BitConstant(uint32_t rootParameterIndex, uint32_t value, uint32_t destOffsetIn32BitValues) override;
        virtual void SetComputeRoot32BitConstants(uint32_t rootParameterIndex, uint32_t num32BitValues, const void* pSrcData, uint32_t destOffsetIn32BitValues) override;

        VkCommandBuffer GetCommandBuffer() const { return m_CommandBuffer; }

    private:
        // Reset all local frame caches
        void ResetFrameCaches();
        void ValidateBoundPipelineState(const RHIPipelineState* pPipelineState) const;

        VkCommandBuffer m_CommandBuffer;
        // Dynamic rendering function pointers (loaded from the Vulkan device)
        PFN_vkCmdBeginRenderingKHR m_pfnCmdBeginRenderingKHR = nullptr;
        PFN_vkCmdEndRenderingKHR m_pfnCmdEndRenderingKHR = nullptr;
        // Named identically to the D3D12 backend's flag on purpose: both track the same public
        // contract (BeginRendering .. EndRendering), even though only Vulkan has a real scope object.
        bool m_InProgressRendering = false;

        // Topology is saved in the pipeline object by default. After using VK_EXT_extended_dynamic_state, 
        // it can be declared as dynamic and changed for each draw call via vkCmdSetPrimitiveTopologyEXT, 
        // which is exactly what D3D12-style IASetPrimitiveTopology expects. The value stored here is just a placeholder.
        PFN_vkCmdSetPrimitiveTopologyEXT m_pfnCmdSetPrimitiveTopologyEXT = nullptr;

        // Cache the current bound render target and its size info, you'll need this later when clearing the render target.
        std::vector<RenderTargetViewVulkan*> m_CurrentRenderTargets;
        VkRect2D m_CurrentRenderArea{};

        // A rendering instance has at most one depth-stencil attachment, so it is cached directly
        // instead of being looked up by index: vkCmdClearAttachments addresses it as attachment 0
        // with a DEPTH/STENCIL aspectMask. HasStencil mirrors RHIRenderingDesc.DepthStencil.HasStencil.
        DepthStencilViewVulkan* m_CurrentDepthTarget = nullptr;
        bool m_CurrentDepthHasStencil = false;

        // Cached currently-bound root signatures (for vkCmdBindDescriptorSets / vkCmdPushConstants access)
        RHIRootSignatureVulkan* m_pCurrentGraphicsRS = nullptr;
        RHIRootSignatureVulkan* m_pCurrentComputeRS = nullptr;
    };

    using GraphicsCommandListVulkan = CommandListVulkan;
    using ComputeCommandListVulkan = CommandListVulkan;
    using CopyCommandListVulkan = CommandListVulkan;

    struct GraphicsQueueRequirementsVulkan : public GraphicsQueueRequirements
    {
        // Set the RHI type to Vulkan
        RHIType GetType() const override { return RHIType::Vulkan; }

        VkSwapchainKHR SwapChain = VK_NULL_HANDLE;
        std::array<VkSemaphore, MAX_FRAMES_IN_FLIGHT> Semaphores;
        uint32_t* nextFenceIndex = nullptr;
        uint32_t imageIndex = 0;
        uint32_t SwapChainBackBufferCount = 0;
        bool VSync = true;

        GraphicsQueueRequirementsVulkan() : GraphicsQueueRequirements() {}
    };

    class GraphicsCommandQueueVulkan : public RHIFrameCommandQueue
    {
    public:
        GraphicsCommandQueueVulkan(RHICmdType InType, VkQueue queue, uint32_t queueFamilyIndex, const VkDevice* device, const VkPhysicalDevice* physicalDevice)
            : RHIFrameCommandQueue(InType)
            , m_Queue(queue)
            , m_QueueFamilyIndex(queueFamilyIndex)
            , m_Device(device)
            , m_PhysicalDevice(physicalDevice){
                // Fence creation info
                VkFenceCreateInfo fenceInfo{};
                fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
                fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

                for (size_t i = 0; i < m_inFlightFences.size(); ++i)
                {
                    VkResult result = vkCreateFence (GetDevice(), &fenceInfo, nullptr, &m_inFlightFences[i]);
                    if (result != VK_SUCCESS)
                    {
                        ThrowErrorMessage("Failed to create a usable in-flight fence");
                    }
                }

                // We choose to create dynamically
                // m_RenderFinishedSemaphores.resize(m_pBackBuffers.size());
                // for (size_t i = 0; i < m_pBackBuffers.size(); i++)
                // {
                //     result = vkCreateSemaphore(GetDevice(), &semaphoreInfo, nullptr, &m_RenderFinishedSemaphores[i]);
                //     if (result != VK_SUCCESS) {
                //         ThrowErrorMessage("Failed to create synchronization objects for an image!");
                //     }
                // }
            }
        ~GraphicsCommandQueueVulkan() override {
            WaitForGPU(); // Wait for GPU to finish

            for (auto renderFinishedSemaphore : m_RenderFinishedSemaphores)
            {
                vkDestroySemaphore(GetDevice(), renderFinishedSemaphore, nullptr);
            }

            for (auto inFlightFence : m_inFlightFences)
            {
                vkDestroyFence(GetDevice(), inFlightFence, nullptr);
            }
        };
        // No copying
        GraphicsCommandQueueVulkan(const GraphicsCommandQueueVulkan&) = delete;
        GraphicsCommandQueueVulkan& operator=(const GraphicsCommandQueueVulkan&) = delete;

        // Now the place where the frame starts will reset the fence,
        // so the frame start has to follow the commit, otherwise it will cause a deadlock.
        void BeginFrame() override;
        void EndFrame() override;
        void Present() override;
        void ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists) override;
        void WaitForGPU() override;

        void SetGraphicsQueueRequirements(GraphicsQueueRequirements* Info) override;
        void ResetCommandPoolMemory(const RHICommandPool* cmdPool) override;
        bool GetTimestampFrequency(uint64_t* frequency) override;
        uint64_t GetFrameIndex() const override;

        // Self Tools Function
        DEFINE_QUEUE_DEVICE_GETTERS(m_Device,m_PhysicalDevice,m_Queue)
    private:
        const VkQueue m_Queue;
        const uint32_t m_QueueFamilyIndex;
        // Here we just store device handle references
        const VkDevice* m_Device;
        const VkPhysicalDevice* m_PhysicalDevice;

        // Set up semaphores and fences These will be used for frame sync in Vulkan because the GPU is always asynchronous
        std::vector<VkSemaphore> m_RenderFinishedSemaphores;
        std::array<VkFence, MAX_FRAMES_IN_FLIGHT> m_inFlightFences;

        // GraphicsQueue Requirements 
        GraphicsQueueRequirementsVulkan m_Requirements;
    };

    class ComputeCommandQueueVulkan : public RHICommandQueue
    {
    public:
        ComputeCommandQueueVulkan(RHICmdType InType, VkQueue queue, uint32_t queueFamilyIndex, const VkDevice* device, const VkPhysicalDevice* physicalDevice)
            : RHICommandQueue(InType)
            , m_Queue(queue)
            , m_QueueFamilyIndex(queueFamilyIndex)
            , m_Device(device)
            , m_PhysicalDevice(physicalDevice){
                // Fence creation info
                VkFenceCreateInfo fenceInfo{};
                fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
                fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

                VkResult result = vkCreateFence (GetDevice(), &fenceInfo, nullptr, &m_ComputeFence);
            }
        ~ComputeCommandQueueVulkan() override{
            WaitForGPU(); // Wait for GPU to finish
            vkDestroyFence (GetDevice(), m_ComputeFence, nullptr);
        };

        void ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists) override;
        void WaitForGPU() override;
        bool GetTimestampFrequency(uint64_t* frequency) override;

        // Self Tools Function
        DEFINE_QUEUE_DEVICE_GETTERS(m_Device,m_PhysicalDevice,m_Queue)
    private:
        const VkQueue m_Queue;
        const uint32_t m_QueueFamilyIndex;
        // Here we just store device handle references
        const VkDevice* m_Device;
        const VkPhysicalDevice* m_PhysicalDevice;

        // Set fences These will be used for frame sync in Vulkan because the GPU is always asynchronous
        VkFence m_ComputeFence = VK_NULL_HANDLE;
    };

    class CopyCommandQueueVulkan : public RHICommandQueue
    {  
    public:
        CopyCommandQueueVulkan(RHICmdType InType, VkQueue queue, uint32_t queueFamilyIndex, const VkDevice* device, const VkPhysicalDevice* physicalDevice)
            : RHICommandQueue(InType)
            , m_Queue(queue)
            , m_QueueFamilyIndex(queueFamilyIndex)
            , m_Device(device)
            , m_PhysicalDevice(physicalDevice){
                // Fence creation info
                VkFenceCreateInfo fenceInfo{};
                fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
                fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

                VkResult result = vkCreateFence (GetDevice(), &fenceInfo, nullptr, &m_CopyFence);
            }
        ~CopyCommandQueueVulkan() override{
            WaitForGPU(); // Wait for GPU to finish
            vkDestroyFence (GetDevice(), m_CopyFence, nullptr);
        };

        void ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists) override;
        void WaitForGPU() override;
        bool GetTimestampFrequency(uint64_t* frequency) override;

        // Self Tools Function
        DEFINE_QUEUE_DEVICE_GETTERS(m_Device,m_PhysicalDevice,m_Queue)
    private:
        const VkQueue m_Queue;
        const uint32_t m_QueueFamilyIndex;
        // Here we just store device handle references
        const VkDevice* m_Device;
        const VkPhysicalDevice* m_PhysicalDevice;

        // Set fences These will be used for frame sync in Vulkan because the GPU is always asynchronous
        VkFence m_CopyFence = VK_NULL_HANDLE;
    };
}
