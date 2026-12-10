#pragma once

#include "Common/VULKANRHI_API.h"
#include <RHIInterface.h>
#include <RHIResource.h>
#include <cstdint>

#include <vulkan/vulkan.h>

// Use Vulkan platform
#if defined(_WIN32)
    #define VK_USE_PLATFORM_WIN32_KHR
    #include <windows.h>
    #include <vulkan/vulkan_win32.h>
#elif defined(__linux__)
    #define VK_USE_PLATFORM_WAYLAND_KHR
    #include <wayland-client.h>
    #include <vulkan/vulkan_wayland.h>
#endif

#include "RHIFormatVulkan.h"
// DescriptorHeap
#include "DescriptorHeapVulKan.h"

#include <string>
#include <vector>
#include <memory>

namespace RHI
{
    class GraphicsCommandQueueVulKan;
    class ComputeCommandQueueVulKan;
    class CopyCommandQueueVulKan;

	struct VulkanLoaclSharedContext
	{
        // version
        uint32_t SdkVkApiVersion = VK_API_VERSION_1_0;
        uint32_t PhysicalDeviceApiVersion = VK_API_VERSION_1_0;

        void clear () {
			SdkVkApiVersion = VK_API_VERSION_1_0;
			PhysicalDeviceApiVersion = VK_API_VERSION_1_0;
        }
	};
    // Local Vulkan Shared Context Statement
	extern VulkanLoaclSharedContext SharedVulkanContextLoacl;

    class VULKANRHI_API DeviceVulKan : public Device
    {
    public:
        DeviceVulKan();
        ~DeviceVulKan() override;
        DeviceVulKan(const DeviceVulKan&) = delete;
        DeviceVulKan& operator=(const DeviceVulKan&) = delete;

        bool Initialize() override;
        void Shutdown() override;
        bool IsValid() const override;
        
        RHIType GetType() const override { return RHIType::VulKan; }
        const std::wstring& GetAdapterName() const override { return m_AdapterName; }
        FeatureLevel GetFeatureLevel() const override;
        
        [[nodiscard]] std::shared_ptr<RHISamplerState> CreateSamplerState(const SamplerStateDesc& desc) override;
        void DeleteSamplerState(std::shared_ptr<RHI::RHISamplerState>& samplerState) override;

        [[nodiscard]] std::shared_ptr<RHIBuffer> CreateBuffer(BufferDesc& desc) override;
        void DeleteBuffer(std::shared_ptr<RHI::RHIBuffer>& buffer) override;

        [[nodiscard]] std::shared_ptr<RHITexture> CreateTexture(const TextureDesc& desc) override;
        void DeleteTexture(std::shared_ptr<RHI::RHITexture>& texture) override;

        RHIDescriptorHandle CreateStandardHeapDescriptorView(RHIBuffer* Buffer,DescriptorRangeType Type) override;
        RHIDescriptorHandle CreateStandardHeapDescriptorView(RHITexture* Texture,DescriptorRangeType Type) override;
        RHIDescriptorHandle CreateSamplerHeapDescriptorView(const SamplerStateDesc& desc) override;
        RHIDescriptorHandle CreateRTVHeapDescriptorView(RHITexture* Texture) override;
        RHIDescriptorHandle CreateDSVHeapDescriptorView(RHITexture* Texture) override;

        [[nodiscard]] std::unique_ptr<RHIVertexShader> CreateVertexShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIPixelShader> CreatePixelShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIGeometryShader> CreateGeometryShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIHullShader> CreateHullShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIDomainShader> CreateDomainShader(const CreateShaderDesc& desc) override;
        [[nodiscard]] std::unique_ptr<RHIComputeShader> CreateComputeShader(const CreateShaderDesc& desc) override;
        // TODO: Get shader model version from device shader model version.
        ShaderModelVersion GetShaderModelVersion() const override;

        [[nodiscard]] std::shared_ptr<RHICommandPool> CreateCommandPool(RHICmdType type) override;
        [[nodiscard]] std::shared_ptr<RHICommandList> CreateCommandList(std::shared_ptr<RHICommandPool>& pool) override;
        [[nodiscard]] RHIFrameCommandQueue* GetFrameCommandQueue() const override;
        [[nodiscard]] RHICommandQueue* GetBasicCommandQueue(RHICmdType Type) const override;

        [[nodiscard]] std::shared_ptr<RHIRootSignature> CreateRootSignature(const RootSignatureDesc& desc) override;
        void DeleteRootSignature(std::shared_ptr<RHI::RHIRootSignature>& rootSignature) override;

        [[nodiscard]] std::shared_ptr<RHIPipelineState> CreateGraphicsPipelineState(const GraphicsPipelineStateDesc& desc) override;
        [[nodiscard]] std::shared_ptr<RHIPipelineState> CreateComputePipelineState(const ComputePipelineStateDesc& desc) override;
        void DeletePipelineState(std::shared_ptr<RHIPipelineState>& pipelineState) override;

        [[nodiscard]] RHIDescriptorHeap* GetDescriptorHeap(RHIDescriptorHeapType type) const override;

        [[nodiscard]] const VkDevice* GetDevice()                   const { return &m_Device; }
        [[nodiscard]] const VkPhysicalDevice* GetPhysicalDevice()   const { return &m_PhysicalDevice; }
        [[nodiscard]] const VkInstance* GetInstance()               const { return &m_Instance; }
        [[nodiscard]] const VkSurfaceKHR* GetVulkanWindowSSurface() const { return &m_Surface; }
        // Create a Vulkan window surface
        bool CreateVulkanWindowSurface(NativeWindowHandle windowHandle);

        uint32_t GetGraphicsQueueFamilyIndex() const { return m_GraphicsQueueFamilyIndex; }
        uint32_t GetComputeQueueFamilyIndex() const { return m_ComputeQueueFamilyIndex; }
        uint32_t GetCopyQueueFamilyIndex() const { return m_CopyQueueFamilyIndex; }

        // VK_EXT_extended_dynamic_state entry points. All are nullptr when the extension is absent.
        [[nodiscard]] PFN_vkCmdBeginRenderingKHR vkCmdBeginRenderingKHR() const noexcept{ return pfnCmdBeginRenderingKHR; }
        [[nodiscard]] PFN_vkCmdEndRenderingKHR vkCmdEndRenderingKHR() const noexcept    { return pfnCmdEndRenderingKHR; }

        [[nodiscard]] PFN_vkCmdSetPrimitiveTopologyEXT  vkCmdSetPrimitiveTopologyEXT()  const noexcept { return pfnCmdSetPrimitiveTopologyEXT; }
        [[nodiscard]] PFN_vkCmdSetCullModeEXT           vkCmdSetCullModeEXT()           const noexcept { return pfnCmdSetCullModeEXT; }
        [[nodiscard]] PFN_vkCmdSetFrontFaceEXT          vkCmdSetFrontFaceEXT()          const noexcept { return pfnCmdSetFrontFaceEXT; }
        [[nodiscard]] PFN_vkCmdSetDepthTestEnableEXT    vkCmdSetDepthTestEnableEXT()    const noexcept { return pfnCmdSetDepthTestEnableEXT; }
        [[nodiscard]] PFN_vkCmdSetDepthWriteEnableEXT   vkCmdSetDepthWriteEnableEXT()   const noexcept { return pfnCmdSetDepthWriteEnableEXT; }
        [[nodiscard]] PFN_vkCmdSetDepthCompareOpEXT     vkCmdSetDepthCompareOpEXT()     const noexcept { return pfnCmdSetDepthCompareOpEXT; }
        [[nodiscard]] PFN_vkCmdSetStencilTestEnableEXT  vkCmdSetStencilTestEnableEXT()  const noexcept { return pfnCmdSetStencilTestEnableEXT; }
        [[nodiscard]] PFN_vkCmdSetStencilOpEXT          vkCmdSetStencilOpEXT()          const noexcept { return pfnCmdSetStencilOpEXT; }
        [[nodiscard]] PFN_vkCmdSetViewportWithCountEXT  vkCmdSetViewportWithCountEXT()  const noexcept { return pfnCmdSetViewportWithCountEXT; }
        [[nodiscard]] PFN_vkCmdSetScissorWithCountEXT   vkCmdSetScissorWithCountEXT()   const noexcept { return pfnCmdSetScissorWithCountEXT; }
    private:
        bool CreateInstance();
        void SetupDebugMessenger();
        bool PickPhysicalDevice();
        bool CreateLogicalDevice();
        void CreateQueues();
        bool CreateDescriptorPools();
        void GetVkExtensionFunctionPointer();

        VkInstance m_Instance = VK_NULL_HANDLE;
        VkPhysicalDevice m_PhysicalDevice = VK_NULL_HANDLE;
        VkDevice m_Device = VK_NULL_HANDLE;
        VkSurfaceKHR m_Surface = VK_NULL_HANDLE;

        // Vulkan debug info callback
        bool m_EnableValidationLayers = false;
        VkDebugUtilsMessengerEXT m_DebugUtilsMessenger = VK_NULL_HANDLE;

        std::wstring m_AdapterName;
        uint32_t SdkVkApiVersion = VK_API_VERSION_1_0;
        uint32_t PhysicalDeviceApiVersion = VK_API_VERSION_1_0;

        uint32_t m_GraphicsQueueFamilyIndex = UINT32_MAX;
        uint32_t m_ComputeQueueFamilyIndex = UINT32_MAX;
        uint32_t m_CopyQueueFamilyIndex = UINT32_MAX;

        std::unique_ptr<GraphicsCommandQueueVulKan> m_GraphicsQueue;
        std::unique_ptr<ComputeCommandQueueVulKan>  m_ComputeQueue;
        std::unique_ptr<CopyCommandQueueVulKan>     m_CopyQueue;

        std::unique_ptr<DescriptorHeapVulKan> m_pStandardHeap;
        std::unique_ptr<DescriptorHeapVulKan> m_pSamplerHeap;
        std::unique_ptr<DescriptorHeapVulKan> m_pRTVHeap;
        std::unique_ptr<DescriptorHeapVulKan> m_pDSVHeap;
        
        // Dynamic rendering is required; on the Vulkan 1.2 path it is provided by VK_KHR_dynamic_rendering.
        PFN_vkCmdBeginRenderingKHR pfnCmdBeginRenderingKHR = nullptr;
        PFN_vkCmdEndRenderingKHR pfnCmdEndRenderingKHR = nullptr;

        // VK_EXT_extended_dynamic_state: It’s optional in Vulkan 1.2, but it’s required for RHI.
        PFN_vkCmdSetPrimitiveTopologyEXT pfnCmdSetPrimitiveTopologyEXT = nullptr;
        PFN_vkCmdSetCullModeEXT          pfnCmdSetCullModeEXT = nullptr;
        PFN_vkCmdSetFrontFaceEXT         pfnCmdSetFrontFaceEXT = nullptr;
        PFN_vkCmdSetDepthTestEnableEXT   pfnCmdSetDepthTestEnableEXT = nullptr;
        PFN_vkCmdSetDepthWriteEnableEXT  pfnCmdSetDepthWriteEnableEXT = nullptr;
        PFN_vkCmdSetDepthCompareOpEXT    pfnCmdSetDepthCompareOpEXT = nullptr;
        PFN_vkCmdSetStencilTestEnableEXT pfnCmdSetStencilTestEnableEXT = nullptr;
        PFN_vkCmdSetStencilOpEXT         pfnCmdSetStencilOpEXT = nullptr;
        PFN_vkCmdSetViewportWithCountEXT pfnCmdSetViewportWithCountEXT = nullptr;
        PFN_vkCmdSetScissorWithCountEXT  pfnCmdSetScissorWithCountEXT = nullptr;
    };

    class VULKANRHI_API SwapChainVulKan : public SwapChain
    {
    public:
        SwapChainVulKan();
        ~SwapChainVulKan() override;
        SwapChainVulKan(const SwapChainVulKan&) = delete;
        SwapChainVulKan& operator=(const SwapChainVulKan&) = delete;

        bool Initialize(Device* device, const SwapChainDesc& desc) override;
        void Shutdown() override;
        bool IsValid() const override;

        void Resize(uint32_t width, uint32_t height) override;
        uint32_t AcquireNextImage() override;

        uint32_t GetWidth() const override { return m_desc.Width; }
        uint32_t GetHeight() const override { return m_desc.Height; }
        RHIRenderTargetView* GetRenderTargetView(uint32_t index) const override;
        RHITextureFormat GetRenderTargetFormat() const override;
        RHITexture* GetBackBuffer(uint32_t index) const override;
        // The driver decides how many images we got, so report what vkGetSwapchainImagesKHR returned
        uint32_t GetBackBufferCount() const override { return static_cast<uint32_t>(m_pBackBuffers.size()); }
        // Get GraphicsQueueRequirements
        std::unique_ptr<GraphicsQueueRequirements> GetGraphicsQueueRequirements() const override;

        VkSwapchainKHR GetSwapChain() const { return m_SwapChain; }
        VkFormat GetFormat() const { return m_SwapChainFormat; }

        // Get the Vulkan device.
        VkDevice GetDevice() const;
        VkPhysicalDevice GetPhysicalDevice() const;
        // Create and Get the Vulkan window surface.
        VkSurfaceKHR GetVulkanWindowSurface() const;
        bool CreateVulkanWindowSurface(NativeWindowHandle windowHandle);

    private:
        bool VkCreateSwapChain();
        bool VkCreateRenderTargetViews();
        bool VkCreateSyncObjects();
        // The pool outlives the images; it is created once and only grows, so a resize never
        // rebuilds it. Command buffers are added here when the image count grows past what we hold.
        bool VkCreateTransitionCommandPool();
        bool VkEnsureTransitionCommandBuffers(uint32_t count);
        void VkDestroyTransitionCommandBuffers();
        /**
         * @brief Put the acquired back buffer into PRESENT_SRC_KHR on its own submit.
         *
         * A presentable image may only be touched between acquire and present, so this transition
         * cannot happen at creation time the way it does for ordinary textures. Doing it here keeps
         * the same promise though: by the time the caller records its first barrier, the image is
         * already in a known layout, so no barrier anywhere has to special-case "first use".
         */
        bool InitializeImageLayoutAfterAcquire(uint32_t imageIndex);
        VkSurfaceFormatKHR ChooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats);
        VkPresentModeKHR ChooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes);
        VkExtent2D ChooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities);

        DeviceVulKan* m_pRHI = nullptr;
        SwapChainDesc m_desc;
        InitialState m_Initialization = InitialState::Shutdown;

        VkSwapchainKHR m_SwapChain = VK_NULL_HANDLE;
        VkFormat m_SwapChainFormat = VK_FORMAT_UNDEFINED;
        VkExtent2D m_SwapChainExtent = {};

        // Because the Vulkan driver might optimize some settings,
        // the final number of buffers could end up being greater than or equal to what we set, so we use a vector.
        std::vector<std::unique_ptr<RHITexture>> m_pBackBuffers;
        std::vector<std::unique_ptr<RHIRenderTargetView>> m_pRenderTargetViews;

        // Set up semaphores These will be used for frame sync in Vulkan because the GPU is always asynchronous
        VkSemaphore m_ImageAvailableSemaphore = VK_NULL_HANDLE;
        // Signaled by the layout transition submit, waited by the frame submit. A binary semaphore
        // can only be waited once, so the frame cannot wait on m_ImageAvailableSemaphore too.
        VkSemaphore m_ImageLayoutReadySemaphore = VK_NULL_HANDLE;
        // One single-use command buffer per back buffer: re-recording one that the GPU may still be
        // executing would be invalid, and an image is only re-acquired after its own submit finished.
        VkCommandPool m_TransitionCommandPool = VK_NULL_HANDLE;
        std::vector<VkCommandBuffer> m_TransitionCommandBuffers;
        // Current available swap chain image index.
        uint32_t m_AvailableSwapChainImageIndex = 0;
    };

    class VULKANRHI_API ShaderCompilerBackendVulKan : public ShaderCompilerBackend
    {
    public:
        ShaderCompilerBackendVulKan() {};
        ~ShaderCompilerBackendVulKan() override { Shutdown(); };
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
