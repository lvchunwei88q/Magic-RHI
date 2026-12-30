#pragma once

#include <dxgi1_6.h>
#include <cstdint>
#include <d3d12.h>

#include <Common/Checker.h>
#include <Common/RHIConfig.h> // RHI configuration

#include <array>
#include <vector>

#include <RHICommandList.h>
#include "ResourceD3D12.h"
#include <wrl.h>

using Microsoft::WRL::ComPtr;

#define DEFINE_QUEUE_DEVICE_GETTERS(Device,m_Queue)                                 \
    ID3D12CommandQueue* GetCommandQueue() const { return m_Queue.Get(); }           \
    ID3D12Device* GetDevice() const { return Device; }

namespace RHI
{
    class CommandPoolD3D12 : public RHICommandPool
    {
        public:
            CommandPoolD3D12(RHICmdType type, ID3D12CommandAllocator* pCmdAllocator)
                : RHICommandPool(type)
                , m_pCommandAllocator(pCmdAllocator) {}
            virtual ~CommandPoolD3D12() = default;

            ID3D12CommandAllocator* GetCommandAllocator() const { return m_pCommandAllocator.Get(); }
            // reset command pool memory
            virtual void Reset() const override;

        private:
            ComPtr<ID3D12CommandAllocator> m_pCommandAllocator;
    };

    class CommandListD3D12 : public RHICommandList
    {
    public:
        CommandListD3D12(CommandPoolD3D12* pCmdPool, ID3D12GraphicsCommandList* pCmdList)
            : RHICommandList(pCmdPool)
            , m_pCommandList(pCmdList)
        {}
        ~CommandListD3D12() override = default;

        // The start and end of the recording
        void BeginRecording() override;
        void EndRecording() override;

        // Input assembler stage
        void IASetPrimitiveTopology(RHIPrimitiveTopology topology, uint32_t controlPointCount = 1) override;
        void IASetVertexBuffers(uint32_t startSlot, uint32_t numBuffers, RHIBuffer* const* ppBuffers, const uint64_t* pOffsets = nullptr) override;
        void IASetIndexBuffer(RHIBuffer* pIndexBuffer, RHIIndexFormat format, uint64_t offset = 0) override;

        // Rasterizer stage
        void RSSetViewports(uint32_t numViewports, const RHIViewport* pViewports) override;
        void RSSetScissorRects(uint32_t numRects, const RHIRect* pRects) override;
        // Output merger stage
        void BeginRendering(const RHIRenderingDesc& desc) override;
        void EndRendering() override;

        // Draw
        void Draw(uint32_t vertexCount, uint32_t startVertexLocation) override;
        void DrawIndexed(uint32_t indexCount, uint32_t startIndexLocation, int32_t baseVertexLocation) override;
        void DrawInstanced(uint32_t vertexCountPerInstance, uint32_t instanceCount, uint32_t startVertexLocation, uint32_t startInstanceLocation) override;
        void DrawIndexedInstanced(uint32_t indexCountPerInstance, uint32_t instanceCount, uint32_t startIndexLocation, int32_t baseVertexLocation, uint32_t startInstanceLocation) override;
        void Dispatch(uint32_t threadGroupCountX, uint32_t threadGroupCountY, uint32_t threadGroupCountZ) override;

        // Clear
        void ClearRenderTargetView(RHIRenderTargetView* pView, const float* colorRGBA) override;
        void ClearDepthStencilView(RHIDepthStencilView* pView, RHIClearFlags clearFlags, float depth, uint8_t stencil) override;

        // Resource operation
        void CopyBufferToBuffer(RHIBuffer* pDstBuffer, RHIBuffer* pSrcBuffer) override;
        void CopyBufferToTexture(RHITexture* pDstTexture, RHIBuffer* pSrcBuffer, const RHITextureCopyDesc& desc) override;
        void CopyTextureToBuffer(RHIBuffer* pDstBuffer, RHITexture* pSrcTexture, const RHITextureCopyDesc& desc) override;
        void CopyTextureToTexture(RHITexture* pDstTexture, RHITexture* pSrcTexture) override;
        void CopyBufferRegion(RHIBuffer* pDstBuffer, uint64_t dstOffset, RHIBuffer* pSrcBuffer, uint64_t srcOffset, uint64_t numBytes) override;

        // Resource barrier
        void ResourceBarrier(uint32_t numBarriers, const BarrierDesc* pBarriers) override;

        // Root signature setting
        void SetGraphicsRootSignature(RHIRootSignature* pRootSignature) override;
        void SetComputeRootSignature(RHIRootSignature* pRootSignature) override;

        // Descriptor heap setting
        void SetDescriptorHeap(RHIDescriptorHeap* pDescriptorHeap) override;

        // Pipeline state setting
        void SetPipelineState(RHIPipelineState* pPipelineState, PipelineStateType stateType) override;

        // Graphics pipeline binding
        void SetGraphicsRootDescriptorTable(uint32_t rootParameterIndex, RHIDescriptorHeap* pDescriptorHeap, uint32_t offsetInDescriptorsFromTableStart) override;
        void SetGraphicsRootConstantBufferView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        void SetGraphicsRootShaderResourceView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        void SetGraphicsRootUnorderedAccessView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        void SetGraphicsRoot32BitConstant(uint32_t rootParameterIndex, uint32_t value, uint32_t destOffsetIn32BitValues) override;
        void SetGraphicsRoot32BitConstants(uint32_t rootParameterIndex, uint32_t num32BitValues, const void* pSrcData, uint32_t destOffsetIn32BitValues) override;

        // Compute pipeline binding
        void SetComputeRootDescriptorTable(uint32_t rootParameterIndex, RHIDescriptorHeap* pDescriptorHeap, uint32_t offsetInDescriptorsFromTableStart) override;
        void SetComputeRootConstantBufferView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        void SetComputeRootShaderResourceView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        void SetComputeRootUnorderedAccessView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) override;
        void SetComputeRoot32BitConstant(uint32_t rootParameterIndex, uint32_t value, uint32_t destOffsetIn32BitValues) override;
        void SetComputeRoot32BitConstants(uint32_t rootParameterIndex, uint32_t num32BitValues, const void* pSrcData, uint32_t destOffsetIn32BitValues) override;

        ID3D12GraphicsCommandList* GetCommandList() const { return m_pCommandList.Get(); }

    private:
        void ValidateBoundPipelineState(const RHIPipelineState* pPipelineState) const;

        ComPtr<ID3D12GraphicsCommandList> m_pCommandList;
        // Tracks BeginRendering / EndRendering pairing. D3D12 has no render-pass object, so this
        // only guards the public contract (Barrier inside a scope, unbalanced calls).
        bool m_InProgressRendering = false;

        // The open scope's attachments and render area. Cached for the same reason the Vulkan
        // backend caches its VkRenderingInfo fields: ClearRenderTargetView / ClearDepthStencilView
        // must reject a view the scope never bound, and must clear the scope's render area rather
        // than the whole surface.
        std::vector<RenderTargetViewD3D12*> m_CurrentRenderTargets;
        DepthStencilViewD3D12* m_CurrentDepthTarget = nullptr;
        bool m_CurrentDepthHasStencil = false;
        // Always a concrete rect: RHIRenderingDesc.RenderArea of zero size is resolved into the full
        // attachment extent when the scope opens, so there is no "unspecified" state to remember.
        D3D12_RECT m_CurrentRenderArea = {};
    };

    using GraphicsCommandListD3D12 = CommandListD3D12;
    using ComputeCommandListD3D12 = CommandListD3D12;
    using CopyCommandListD3D12 = CommandListD3D12;

    struct GraphicsQueueRequirementsD3D12 : public GraphicsQueueRequirements
    {
        // Set the RHI type to D3D12
        RHIType GetType() const override { return RHIType::D3D12; }

        IDXGISwapChain1* SwapChain = nullptr;
        UINT64 imageIndex = 0;
        bool VSync = true;
        // Whether the swap chain was created with DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING.
        bool AllowTearing = false;

        GraphicsQueueRequirementsD3D12() : GraphicsQueueRequirements() {}
    };

    class GraphicsCommandQueueD3D12 : public RHIFrameCommandQueue
    {
    public:
        GraphicsCommandQueueD3D12(RHICmdType InType, ID3D12CommandQueue* pQueue, ID3D12Device* InDevice)
            : RHIFrameCommandQueue(InType)
            , m_pCommandQueue(pQueue)
            , m_Device(InDevice) {
                ThrowIfFailed (GetDevice ()->CreateFence (
                    0,D3D12_FENCE_FLAG_NONE,
                    IID_PPV_ARGS (&m_Fence)
                ));
                m_fenceEvent = CreateEvent(nullptr,FALSE,FALSE,nullptr);
                if (!m_fenceEvent) {
                    ThrowErrorMessage("Failed to create fence event");
                }
            }
        ~GraphicsCommandQueueD3D12() override;
        // No copying
        GraphicsCommandQueueD3D12(const GraphicsCommandQueueD3D12&) = delete;
        GraphicsCommandQueueD3D12& operator=(const GraphicsCommandQueueD3D12&) = delete;

        void BeginFrame() override;
        void ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists) override;
        void EndFrame() override;
        void Present() override;
        void WaitForGPU() override;

        void SetGraphicsQueueRequirements(GraphicsQueueRequirements* Info) override;
        void ResetCommandPoolMemory(const RHICommandPool* cmdPool) override;
        bool GetTimestampFrequency(uint64_t* frequency) override; // Get timestamp frequency 只需要获取一次
        uint64_t GetFrameIndex() const override;

        DEFINE_QUEUE_DEVICE_GETTERS(m_Device,m_pCommandQueue);
    private:
        ComPtr<ID3D12CommandQueue> m_pCommandQueue;
        ID3D12Device* m_Device;
        
        // Synchronization objects.
        HANDLE m_fenceEvent;
        ComPtr<ID3D12Fence> m_Fence;
        UINT64 m_CurrentFenceValue = 0; // fence values
        std::array<UINT64, RHI_MULTI_BUFFERING> m_FrameFenceValues = {0};
        UINT64 m_CurrentFrameIndex = 0;
        
        // GraphicsQueue Requirements
        GraphicsQueueRequirementsD3D12 m_Requirements;
    };

    class ComputeCommandQueueD3D12 : public RHICommandQueue
    {
    public:
        ComputeCommandQueueD3D12(RHICmdType InType, ID3D12CommandQueue* pQueue, ID3D12Device* InDevice)
            : RHICommandQueue(InType)
            , m_pCommandQueue(pQueue)
            , m_Device(InDevice) {
                ThrowIfFailed(GetDevice()->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence)));
                // Create fenceEvent
                m_fenceEvent = CreateEvent(nullptr,FALSE,FALSE,nullptr);
                if (!m_fenceEvent)
                    ThrowErrorMessage("Failed to create fence event");
            }
        ~ComputeCommandQueueD3D12() override;
        // No copying
        ComputeCommandQueueD3D12(const ComputeCommandQueueD3D12&) = delete;
        ComputeCommandQueueD3D12& operator=(const ComputeCommandQueueD3D12&) = delete;

        void ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists) override;
        void WaitForGPU() override;
        bool GetTimestampFrequency(uint64_t* frequency) override; // Get timestamp frequency 只需要获取一次

        DEFINE_QUEUE_DEVICE_GETTERS(m_Device,m_pCommandQueue);
    private:
        ComPtr<ID3D12CommandQueue> m_pCommandQueue;
        ID3D12Device* m_Device;
        
        // Synchronization objects.
        uint64_t m_CurrentFenceValue = 0;
        HANDLE m_fenceEvent;
        ComPtr<ID3D12Fence> m_Fence;
    };

    class CopyCommandQueueD3D12 : public RHICommandQueue
    {
    public:
        CopyCommandQueueD3D12(RHICmdType InType, ID3D12CommandQueue* pQueue, ID3D12Device* InDevice)
            : RHICommandQueue(InType)
            , m_pCommandQueue(pQueue)
            , m_Device(InDevice) {
                ThrowIfFailed(GetDevice()->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence)));
                // Create fenceEvent
                m_fenceEvent = CreateEvent(nullptr,FALSE,FALSE,nullptr);
                if (!m_fenceEvent)
                    ThrowErrorMessage("Failed to create fence event");
            }
        ~CopyCommandQueueD3D12() override;
        // No copying
        CopyCommandQueueD3D12(const CopyCommandQueueD3D12&) = delete;
        CopyCommandQueueD3D12& operator=(const CopyCommandQueueD3D12&) = delete;

        void ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists) override;
        void WaitForGPU() override;
        bool GetTimestampFrequency(uint64_t* frequency) override; // Get timestamp frequency 只需要获取一次

        DEFINE_QUEUE_DEVICE_GETTERS(m_Device,m_pCommandQueue);
    private:
        ComPtr<ID3D12CommandQueue> m_pCommandQueue;
        ID3D12Device* m_Device;
        
        // Synchronization objects.
        uint64_t m_CurrentFenceValue = 0;
        HANDLE m_fenceEvent;
        ComPtr<ID3D12Fence> m_Fence;
    };
}
