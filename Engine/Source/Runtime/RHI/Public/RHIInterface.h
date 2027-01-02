#pragma once

#include "Common/RHI_API.h"
#include "Common/RHITypes.h"
#include "Common/RHIFeatureLevel.h"
#include "Common/RHIDefinitions.h"
// Platform Check
#include "RHIPlatformDetection.h"

// Resource types, memory pool and descriptor pool descriptions / base classes
#include "RHIResource.h"
#include "RHIMemoryPool.h"
#include "RHIDescriptorHeap.h"
#include "RHICommandList.h"

// form core minimal
#include <CoreMinimal.h>

#include <memory>
#include <string>
#include "Common/RHIConfig.h" // RHI configuration


namespace RHI
{
    /*
     * We used smart pointers in the class, so when defining the pointers,
     * we must already have complete information about these forward-declared classes,
     * otherwise it will cause undefined issues.
     */
    // CommandList & CommandQueue Forward Declaration
    class RHICommandPool;
    class RHICommandList;
    class RHICommandQueue;
    class RHIFrameCommandQueue;
    // forward declarations
    struct BufferDesc;
    class RHIBuffer;
    class RHITexture;
    class RHIRenderTargetView;
    class RHIDepthStencilView;
    // forward shader type
    struct ShaderCompileDesc;
    class RHIVertexShader;
    class RHIPixelShader;
    class RHIGeometryShader;
    class RHIHullShader;
    class RHIDomainShader;
    class RHIComputeShader;

    class RHIRootSignature;
    class RHIRootSignatureTemplateInfo;
    struct RootSignatureDesc;

    class RHIPipelineState;
    struct GraphicsPipelineStateDesc;
    struct ComputePipelineStateDesc;

    class RHI_API Device
    {
    public:
        /**
         * @brief
         */
        virtual ~Device() = default;

        /**
         * @brief
         * @return
         */
        virtual bool Initialize() = 0;
        /**
         * @brief
         */
        virtual void Shutdown() = 0;
        /**
         * @brief
         * @return
         */
        virtual bool IsValid() const = 0;
        
        /**
         * @brief
         * @return
         */
        virtual RHIType GetType() const = 0;
        /**
         * @brief
         * @return
         */
        virtual const std::wstring& GetAdapterName() const = 0;
        /**
         * @brief
         * @return
         */
        virtual FeatureLevel GetFeatureLevel() const = 0;

        /**
         * @brief Create a Default-heap (GPU-local) buffer.
         * @param desc Buffer description.
         * @param pool Optional explicit Default-heap memory pool to allocate from.
         * @return The buffer, or nullptr if the backend could not create it.
         */
        [[nodiscard]] virtual std::shared_ptr<RHIDefaultBuffer> CreateDefaultBuffer(const BufferDesc& desc, RHIMemoryPool* pool = nullptr) = 0;
        /**
         * @brief Create an Upload-heap (CPU-writable) buffer.
         * @param desc Buffer description.
         * @param pool Optional explicit Upload-heap memory pool to allocate from.
         * @return The buffer, or nullptr if the backend could not create it.
         */
        [[nodiscard]] virtual std::shared_ptr<RHIUploadBuffer> CreateUploadBuffer(const BufferDesc& desc, RHIMemoryPool* pool = nullptr) = 0;
        /**
         * @brief Create a Readback-heap (CPU-readable) buffer.
         * @param desc Buffer description.
         * @param pool Optional explicit Readback-heap memory pool to allocate from.
         * @return The buffer, or nullptr if the backend could not create it.
         */
        [[nodiscard]] virtual std::shared_ptr<RHIReadbackBuffer> CreateReadbackBuffer(const BufferDesc& desc, RHIMemoryPool* pool = nullptr) = 0;

        /**
         * @brief Release a buffer created by CreateDefaultBuffer.
         * @param buffer Buffer to release; reset to nullptr on return.
         */
        virtual void DeleteDefaultBuffer(std::shared_ptr<RHIDefaultBuffer>& buffer) = 0;
        /**
         * @brief Release a buffer created by CreateUploadBuffer.
         * @param buffer Buffer to release; reset to nullptr on return.
         */
        virtual void DeleteUploadBuffer(std::shared_ptr<RHIUploadBuffer>& buffer) = 0;
        /**
         * @brief Release a buffer created by CreateReadbackBuffer.
         * @param buffer Buffer to release; reset to nullptr on return.
         */
        virtual void DeleteReadbackBuffer(std::shared_ptr<RHIReadbackBuffer>& buffer) = 0;

        /**
         * @brief Create a GPU texture.
         *
         * The description is validated against what both backends can actually deliver: a depth
         * format cannot be a color render target, a 3D texture cannot be an MRT attachment, an
         * MSAA texture cannot have mip levels, and Usage must not be empty. Violations throw, they
         * are never silently corrected.
         *
         * @param desc Texture description
         * @param pool Optional explicit memory pool to allocate from.
         *             When nullptr, the backend allocator uses its default behavior.
         * @return The texture, or nullptr if the backend could not create it
         */
        [[nodiscard]] virtual std::shared_ptr<RHITexture> CreateTexture(const TextureDesc& desc, RHIMemoryPool* pool = nullptr) = 0;
        /**
         * @brief
         * @param texture
         */
        virtual void DeleteTexture(std::shared_ptr<RHITexture>& texture) = 0;

        /**
         * @brief Create an offscreen render target view (RTV) from a texture.
         * @param texture Texture the view is created from; it must be usable as a render target.
         * @param desc Explicit subresource range and format of the view.
         * @return The created view, or nullptr if creation fails.
         */
        [[nodiscard]] virtual std::shared_ptr<RHIRenderTargetView> CreateRenderTargetView(
            RHITexture* texture, const TextureViewDesc& desc) = 0;
        /**
         * @brief Destroy a render target view created by CreateRenderTargetView.
         * @param renderTargetView View to release; reset to nullptr on return.
         */
        virtual void DeleteRenderTargetView(std::shared_ptr<RHIRenderTargetView>& renderTargetView) = 0;

        /**
         * @brief Create an offscreen depth-stencil view (DSV) from a texture.
         * @param texture Texture the view is created from; it must be usable as a depth-stencil target.
         * @param desc Explicit format, subresource range and aspect of the view.
         * @return The created view, or nullptr if creation fails.
         */
        [[nodiscard]] virtual std::shared_ptr<RHIDepthStencilView> CreateDepthStencilView(
            RHITexture* texture, const TextureViewDesc& desc) = 0;
        /**
         * @brief Destroy a depth-stencil view created by CreateDepthStencilView.
         * @param depthStencilView View to release; reset to nullptr on return.
         */
        virtual void DeleteDepthStencilView(std::shared_ptr<RHIDepthStencilView>& depthStencilView) = 0;

        /**
         * @brief Create an explicit resource memory pool (VmaPool / D3D12MA pool).
         *
         * The returned pool is owned by the caller through the shared pointer; the
         * device does not keep an exclusive reference to it.
         * @param desc Pool memory type and block growth settings.
         */
        [[nodiscard]] virtual std::shared_ptr<RHIMemoryPool> CreateMemoryPool(const RHIPoolDesc& desc) = 0;

        /**
         * @brief Create a descriptor heap/pool with per-type quotas
         *        (D3D12 descriptor heaps / a Vulkan VkDescriptorPool).
         * @param desc Maximum set count and per-descriptor-type capacities.
         */
        [[nodiscard]] virtual std::shared_ptr<RHIDescriptorHeap> CreateDescriptorHeap(const DescriptorPoolCreateInfo& desc) = 0;

        /**
         * @brief In our design, all the work of compiling shaders should be fully done in RHIShaderCompiler.
         * Here, we only deal with creating the shader structures for the corresponding platform,
         * and we need to pass in the shader bytecode, so calling it should be really fast.
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::unique_ptr<RHIVertexShader> CreateVertexShader(const CreateShaderDesc& desc) = 0;
        /**
         * @brief
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::unique_ptr<RHIPixelShader> CreatePixelShader(const CreateShaderDesc& desc) = 0;
        /**
         * @brief
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::unique_ptr<RHIGeometryShader> CreateGeometryShader(const CreateShaderDesc& desc) = 0;
        /**
         * @brief
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::unique_ptr<RHIHullShader> CreateHullShader(const CreateShaderDesc& desc) = 0;
        /**
         * @brief
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::unique_ptr<RHIDomainShader> CreateDomainShader(const CreateShaderDesc& desc) = 0;
        /**
         * @brief
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::unique_ptr<RHIComputeShader> CreateComputeShader(const CreateShaderDesc& desc) = 0;
        /**
         * @brief
         * @return
         */
        virtual ShaderModelVersion GetShaderModelVersion() const = 0;

        /**
         * @brief
         * @param type
         * @return
         */
        [[nodiscard]] virtual std::shared_ptr<RHICommandPool> CreateCommandPool(RHICmdType type) = 0;
        /**
         * @brief
         * @param pool
         * @return
         */
        [[nodiscard]] virtual std::shared_ptr<RHICommandList> CreateCommandList(std::shared_ptr<RHICommandPool>& pool) = 0;
        /**
         * @brief
         * @return
         */
        [[nodiscard]] virtual RHIFrameCommandQueue* GetFrameCommandQueue() const = 0;
        /**
         * @brief
         * @param Type
         * @return
         */
        [[nodiscard]] virtual RHICommandQueue* GetBasicCommandQueue(RHICmdType Type) const = 0;

        /**
         * @brief Creates a root signature from the root signature description and descriptor heap template info.
         * @param desc Root signature description containing the logical descriptor quota and root constant parameters.
         * @param pTemplateInfo Template info obtained from RHIDescriptorHeap::GetRootSignatureTemplateInfo(); may be null when only root constants are declared.
         * @return
         */
        [[nodiscard]] virtual std::shared_ptr<RHIRootSignature> CreateRootSignature(
            const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo) = 0;
        /**
         * @brief
         * @param rootSignature
         */
        virtual void DeleteRootSignature(std::shared_ptr<RHIRootSignature>& rootSignature) = 0;

        /**
         * @brief
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::shared_ptr<RHIPipelineState> CreateGraphicsPipelineState(const GraphicsPipelineStateDesc& desc) = 0;
        /**
         * @brief
         * @param desc
         * @return
         */
        [[nodiscard]] virtual std::shared_ptr<RHIPipelineState> CreateComputePipelineState(const ComputePipelineStateDesc& desc) = 0;
        /**
         * @brief
         * @param pipelineState
         */
        virtual void DeletePipelineState(std::shared_ptr<RHIPipelineState>& pipelineState) = 0;

    protected:
        InitialState m_Initialization;
    };

    /**
     * @brief Native Window Handle
     *
     * Field names carry no platform meaning; the platform decides what each one points at:
     * - Windows: `Window` = HWND, `Instance` = HINSTANCE
     * - Wayland: `Window` = wl_surface*, `Instance` = wl_display*
     *
     * The caller fills both from its windowing layer (PLFW), and the backend that cannot use the pair
     * it is given must say so instead of reinterpreting the fields.
     */
    struct NativeWindowHandle {
        uint64_t Window   = 0;
        uint64_t Instance = 0;
    };

    /**
     * @brief How deep the caller wants the swap chain to be, expressed as intent rather than a number.
     *
     * This is an expectation, not a contract: a backend that cannot benefit from a deeper chain is
     * free to ignore it. D3D12 does exactly that and keeps RHI_MULTI_BUFFERING buffers, because DXGI
     * has no acquire step and the extra image only adds latency. The real count is always the one
     * reported by ISwapChain::GetBackBufferCount(); size every per-image resource from that, never
     * from this enum.
     */
    enum class RHISwapChainDepth : uint32_t
    {
        /**
         * Backend standard: D3D12 creates RHI_MULTI_BUFFERING buffers, Vulkan requests
         * minImageCount + 1. This is the right choice unless a measurement says otherwise.
         */
        Default = 0,

        /**
         * One buffer more than Default. It exists for scenes where the CPU and GPU frame times are
         * close (roughly within 20%) and the CPU keeps running ahead of the GPU.
         *
         * @note Implemented by Vulkan only. The CPU stops stalling inside vkAcquireNextImageKHR while
         *       the presentation engine still owns every image - measured about +10% throughput on a
         *       balanced full-screen fluid scene. D3D12 ignores this value on purpose: it has no
         *       acquire step (the wait lives inside Present), a fourth buffer measured as no gain, and
         *       the only real effect would be one more frame of latency. Never assume the extra buffer
         *       exists; GetBackBufferCount() is the only answer.
         * @note What it costs: one extra back buffer of memory, and one extra frame of latency when
         *       VSync is on (with VSync off the extra image stays idle and latency is unchanged).
         * @note When it does nothing: if the GPU is clearly the bottleneck (GPU frame time two times
         *       the CPU's or more) the present call already throttles the CPU and the queue never
         *       fills up; if the CPU is clearly the bottleneck the image is consumed too slowly to
         *       ever run out. Only the balanced case benefits.
         */
        ExtraBuffer = 1,
    };

    /**
     * @brief Swap Chain Description.
     */
    struct SwapChainDesc
    {
        NativeWindowHandle WindowHandle;
        uint32_t Width      = UINT_INITIAL_VALUE;
        uint32_t Height     = UINT_INITIAL_VALUE;
        /**
         * @brief Whether presenting waits for the vertical blank.
         *
         * This is a behaviour contract, not a frame rate promise:
         * - true : both backends wait for the vertical blank, the frame rate is capped at the display
         *          refresh rate and nothing tears.
         * - false: both backends try to keep presenting without blocking. That means tearing is allowed
         *          (D3D12 with DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING, Vulkan with IMMEDIATE) or, when tearing
         *          is unavailable, the queued frame is dropped instead (Vulkan MAILBOX).
         *
         * Window mode still hands the picture to the desktop compositor, so "false" is best effort: if a
         * backend cannot deliver it, it emits a warning at swap chain creation instead of silently
         * behaving like "true".
         */
        bool VSync = false;

        /**
         * @brief Requested depth of the swap chain. See RHISwapChainDepth for what each value buys.
         * @note A request, not a promise: a backend may ignore it entirely (D3D12 currently does).
         *       Query ISwapChain::GetBackBufferCount() for the real count and size every per-image
         *       resource from it.
         */
        RHISwapChainDepth Depth = RHISwapChainDepth::Default;
    };

    class RHI_API SwapChain
    {
    public:
        /**
         * @brief
         */
        virtual ~SwapChain() = default;

        /**
         * @brief
         * @param device
         * @param desc
         * @return
         */
        virtual bool Initialize(Device* device, const SwapChainDesc& desc) = 0;
        /**
         * @brief
         */
        virtual void Shutdown() = 0;
        /**
         * @brief
         * @return
         */
        virtual bool IsValid() const = 0;

        /**
         * @brief Resetting the swap chain size—actually, you don't really have to reset it, RHI won't give a warning for that anyway.
         * @param width
         * @param height
         */
        virtual void Resize(uint32_t width, uint32_t height) = 0;
        /**
         * @brief Acquire the next available image from the swap chain for rendering.
         * This function should be called once per frame before rendering to the swap chain.
         * @return The index of the acquired image.
         */
        virtual uint32_t AcquireNextImage() = 0;

        /**
         * @brief
         * @return
         */
        virtual uint32_t GetWidth() const = 0;
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetHeight() const = 0;

        /**
         * @brief
         * @param index
         * @return
         */
        virtual RHIRenderTargetView* GetRenderTargetView(uint32_t index) const = 0;
        /**
         * @brief
         * @return
         */
        virtual RHITextureFormat GetRenderTargetFormat() const = 0;
        /**
         * @brief
         * @param index
         * @return
         */
        virtual RHITexture* GetBackBuffer(uint32_t index) const = 0;
        /**
         * @brief Number of images the swap chain actually rotates through.
         * @note This is the backend's answer, not RHI_MULTI_BUFFERING: D3D12 creates exactly
         *       RHI_MULTI_BUFFERING buffers, while Vulkan may receive more images than requested.
         *       Per-image resources must be sized from this value and indexed by AcquireNextImage().
         */
        virtual uint32_t GetBackBufferCount() const = 0;
        /**
         * @brief
         * @return
         */
        virtual std::unique_ptr<GraphicsQueueRequirements> GetGraphicsQueueRequirements() const = 0;

    protected:
        InitialState m_Initialization;
    };

    /**
     * @brief This should be handled by RHI's RHIShaderCompiler system, users usually don't need to use it.
     */
    class RHI_API ShaderCompilerBackend
    {
    public:
        /**
         * @brief
         */
        virtual ~ShaderCompilerBackend() = default;
        /**
         * @brief
         * @return
         */
        virtual bool Initialize() = 0;
        /**
         * @brief
         */
        virtual void Shutdown() = 0;
        /**
         * @brief
         * @return
         */
        virtual bool IsValid() const = 0;

        /**
         * @brief
         * @param options
         * @return
         */
        virtual ShaderCompileOptionInternal AddBackendArguments(const ShaderCompileOptions& options) = 0;
        /**
         * @brief
         * @param options
         * @param postProcessArgs
         * @param in_result
         * @param out_result
         */
        virtual void PostProcessShader(const ShaderCompileOptions& options, const ShaderPostProcessArgs* postProcessArgs, 
            const ShaderCompileResult& in_result, ShaderCompileResult& out_result) = 0;
        /**
         * @brief
         * @return
         */
        virtual ShaderPipelineGenerationMode GetShaderPipelineGenerationMode() = 0;

        // ------------------- Tools -------------------
        /**
         * @brief
         * @return
         */
        virtual std::string SPIRVCompileEnvironment() const = 0;
    protected:
        InitialState m_Initialization;
    };
}
