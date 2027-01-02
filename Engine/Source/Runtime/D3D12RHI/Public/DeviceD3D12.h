#pragma once

#include "Common/D3D12RHI_API.h"
#include <RHIInterface.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include "FormatD3D12.h"

// DescriptorHeap
#include "DescriptorHeapD3D12.h"
// RTV/DSV DescriptorPool
#include "ViewDescriptorPoolD3D12.h"
// MemoryPool
#include "MemoryPoolD3D12.h"
// D3D12MemoryAllocator
#include <D3D12MemAlloc.h>

#include <thread>
#include <atomic> 
#include <vector>
#include <wrl.h> // ComPtr
using Microsoft::WRL::ComPtr;

namespace RHI
{
    // CommandQueue Forward Declaration
    class GraphicsCommandQueueD3D12;
    class ComputeCommandQueueD3D12;
    class CopyCommandQueueD3D12;

    struct D3D12LoaclSharedContext
    {
        D3D_FEATURE_LEVEL FeatureLevel = D3D_FEATURE_LEVEL_1_0_GENERIC;

        // D3D12MA allocator bound to the current ID3D12Device. It is created
        // after the device is ready and released before the device is destroyed.
        D3D12MA::Allocator* Allocator = nullptr;

        void CreateAllocator(ID3D12Device* device, IDXGIAdapter* adapter);
        void DestroyAllocator();

        void clear () {
            FeatureLevel = D3D_FEATURE_LEVEL_1_0_GENERIC;
        }
    };
    // Local D3D12 Shared Context Statement
    extern D3D12LoaclSharedContext SharedD3D12ContextLoacl;


    class D3D12RHI_API DeviceD3D12 : public Device
    {
    public:
        DeviceD3D12();
        ~DeviceD3D12() override;
        DeviceD3D12(const DeviceD3D12&) = delete;
        DeviceD3D12& operator=(const DeviceD3D12&) = delete;

        bool Initialize() override;
        void Shutdown() override;
        bool IsValid() const override;
        
        RHIType GetType() const override { return RHIType::D3D12; }
        const std::wstring& GetAdapterName() const override { return m_AdapterName; }
        FeatureLevel GetFeatureLevel() const override;
        
        [[nodiscard]] std::shared_ptr<RHIDefaultBuffer> CreateDefaultBuffer(const BufferDesc& desc, RHIMemoryPool* pool) override;
        [[nodiscard]] std::shared_ptr<RHIUploadBuffer> CreateUploadBuffer(const BufferDesc& desc, RHIMemoryPool* pool) override;
        [[nodiscard]] std::shared_ptr<RHIReadbackBuffer> CreateReadbackBuffer(const BufferDesc& desc, RHIMemoryPool* pool) override;
        void DeleteDefaultBuffer(std::shared_ptr<RHI::RHIDefaultBuffer>& buffer) override;
        void DeleteUploadBuffer(std::shared_ptr<RHI::RHIUploadBuffer>& buffer) override;
        void DeleteReadbackBuffer(std::shared_ptr<RHI::RHIReadbackBuffer>& buffer) override;

        [[nodiscard]] std::shared_ptr<RHITexture> CreateTexture(const TextureDesc& desc, RHIMemoryPool* pool) override;
        void DeleteTexture(std::shared_ptr<RHI::RHITexture>& texture) override;

        [[nodiscard]] std::shared_ptr<RHIRenderTargetView> CreateRenderTargetView(
            RHITexture* texture, const TextureViewDesc& desc) override;
        void DeleteRenderTargetView(std::shared_ptr<RHIRenderTargetView>& renderTargetView) override;

        [[nodiscard]] std::shared_ptr<RHIDepthStencilView> CreateDepthStencilView(
            RHITexture* texture, const TextureViewDesc& desc) override;
        void DeleteDepthStencilView(std::shared_ptr<RHIDepthStencilView>& depthStencilView) override;

        [[nodiscard]] std::shared_ptr<RHIMemoryPool> CreateMemoryPool(const RHIPoolDesc& desc) override;
        [[nodiscard]] std::shared_ptr<RHIDescriptorHeap> CreateDescriptorHeap(const DescriptorPoolCreateInfo& desc) override;

        [[nodiscard]] std::unique_ptr<RHIVertexShader> CreateVertexShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIPixelShader> CreatePixelShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIGeometryShader> CreateGeometryShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIHullShader> CreateHullShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIDomainShader> CreateDomainShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIComputeShader> CreateComputeShader(const CreateShaderDesc& desc) override;
        ShaderModelVersion GetShaderModelVersion() const override;

        [[nodiscard]] std::shared_ptr<RHICommandPool> CreateCommandPool(RHICmdType type) override;
        [[nodiscard]] std::shared_ptr<RHICommandList> CreateCommandList(std::shared_ptr<RHICommandPool>& pool) override;
        [[nodiscard]] RHIFrameCommandQueue* GetFrameCommandQueue() const override;
        [[nodiscard]] RHICommandQueue* GetBasicCommandQueue(RHICmdType Type) const override;

        [[nodiscard]] std::shared_ptr<RHIRootSignature> CreateRootSignature(
            const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo) override;
        void DeleteRootSignature(std::shared_ptr<RHI::RHIRootSignature>& rootSignature) override;

        [[nodiscard]] std::shared_ptr<RHIPipelineState> CreateGraphicsPipelineState(const GraphicsPipelineStateDesc& desc) override;
        [[nodiscard]] std::shared_ptr<RHIPipelineState> CreateComputePipelineState(const ComputePipelineStateDesc& desc) override;
        void DeletePipelineState(std::shared_ptr<RHIPipelineState>& pipelineState) override;

        ID3D12Device* GetDevice() const { return m_pDevice.Get(); }
        IDXGIAdapter1* GetAdapter() const { return m_pAdapter.Get(); }

    private:
        void CreateLogicalDevice(UINT dxgiFactoryFlags);
        void RegisterDebugInfoCallback();
        void CreateQueues();

        // RTV/DSV descriptor slot allocation and release, used by the offscreen view create/delete paths.
        bool AllocateRenderTargetViewSlot(ViewDescriptorSlotD3D12& OutSlot);
        void FreeRenderTargetViewSlot(const ViewDescriptorSlotD3D12& Slot);
        bool AllocateDepthStencilViewSlot(ViewDescriptorSlotD3D12& OutSlot);
        void FreeDepthStencilViewSlot(const ViewDescriptorSlotD3D12& Slot);

        ComPtr<ID3D12Device> m_pDevice;
        std::wstring m_AdapterName;
        D3D_FEATURE_LEVEL m_FeatureLevel;
        
        ComPtr<IDXGIAdapter1> m_pAdapter; // GPU

        // D3D12's debug message queue and message flags
        ComPtr<ID3D12InfoQueue1> m_pInfoQueue1;
        DWORD m_infoQueueCallbackCookie = 0;
        // D3D12's debug message queue and message flags -> pollingThread
        ComPtr<ID3D12InfoQueue> m_pInfoQueue;
        std::thread g_pollingThread;
        std::atomic<bool> g_pollingRunning{ false };

        // CommandQueue
        std::unique_ptr<GraphicsCommandQueueD3D12> m_GraphicsQueue;
        std::unique_ptr<ComputeCommandQueueD3D12> m_ComputeQueue;
        std::unique_ptr<CopyCommandQueueD3D12> m_CopyQueue;

        std::unique_ptr<DescriptorHeapD3D12> m_pStandardHeap;
        std::unique_ptr<DescriptorHeapD3D12> m_pSamplerHeap;

        // Independent descriptor pools for offscreen RTV/DSV, separate from shader-visible descriptor heaps.
        std::unique_ptr<ViewDescriptorPoolD3D12> m_RTVViewSlotPool;
        std::unique_ptr<ViewDescriptorPoolD3D12> m_DSVViewSlotPool;
    };

    class D3D12RHI_API SwapChainD3D12 : public SwapChain
    {
    public:
        SwapChainD3D12();
        ~SwapChainD3D12() override;
        SwapChainD3D12(const SwapChainD3D12&) = delete;
        SwapChainD3D12& operator=(const SwapChainD3D12&) = delete;

        bool Initialize(Device* device, const SwapChainDesc& desc) override;
        void Shutdown() override;
        bool IsValid() const override;

        void Resize(uint32_t width, uint32_t height) override;
        /**
         * @brief Returns the index of the next available back buffer.
         */
        uint32_t AcquireNextImage() override;

        uint32_t GetWidth() const override { return m_desc.Width; }
        uint32_t GetHeight() const override { return m_desc.Height; }
        // Get render target view
        RHIRenderTargetView* GetRenderTargetView(uint32_t index) const override;
        // Get render target format
        RHITextureFormat GetRenderTargetFormat() const override;
        // Get back buffer
        RHITexture* GetBackBuffer(uint32_t index) const override;
        // BufferCount is fixed at creation, so the answer is the same as the array size
        uint32_t GetBackBufferCount() const override { return RHI_MULTI_BUFFERING; }
        // Get graphicsQueueRequirements
        std::unique_ptr<GraphicsQueueRequirements> GetGraphicsQueueRequirements() const override;

        IDXGISwapChain3* GetSwapChain3() const { return m_pSwapChain3.Get(); }
        IDXGISwapChain1* GetSwapChain() const { return m_pSwapChain1.Get(); }

    private:
        DeviceD3D12* m_pRHI;

        void CreateRenderTargetView();

        ComPtr<IDXGISwapChain3> m_pSwapChain3;
        ComPtr<IDXGISwapChain1> m_pSwapChain1;
        ComPtr<ID3D12DescriptorHeap> m_pRtvHeap;
        std::unique_ptr<RHITexture> m_pBackBuffers[RHI_MULTI_BUFFERING];
        std::unique_ptr<RHIRenderTargetView> m_pRenderTargetViews[RHI_MULTI_BUFFERING];

        SwapChainDesc m_desc;
        // Fixed at creation: Present decides per frame whether to use it, but the chain either has
        // the allow-tearing flag or it does not.
        bool m_bAllowTearing = false;
    };

    class D3D12RHI_API ShaderCompilerBackendD3D12 : public ShaderCompilerBackend
    {
    public:
        ShaderCompilerBackendD3D12() {};
        ~ShaderCompilerBackendD3D12() override { Shutdown();  };
        bool Initialize() override;
        void Shutdown() override;
        bool IsValid() const override;

        ShaderCompileOptionInternal AddBackendArguments(const ShaderCompileOptions& options) override;
        void PostProcessShader(const ShaderCompileOptions& options, const ShaderPostProcessArgs* postProcessArgs, 
            const ShaderCompileResult& in_result, ShaderCompileResult& out_result) override;
        ShaderPipelineGenerationMode GetShaderPipelineGenerationMode() override;

        // ------------------- Tools -------------------
        std::string SPIRVCompileEnvironment() const override;
    private:
    };
    
}
