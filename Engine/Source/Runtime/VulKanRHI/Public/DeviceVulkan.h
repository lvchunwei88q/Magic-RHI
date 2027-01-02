#pragma once

#include "Common/VulkanRHI_API.h"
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

#include "FormatVulkan.h"
// DescriptorHeap
#include "DescriptorHeapVulkan.h"
// MemoryPool
#include "MemoryPoolVulkan.h"
// VulkanMemoryAllocator
#include <vk_mem_alloc.h>

#include <string>
#include <vector>
#include <array>
#include <memory>

// This amount can keep the GPU running all the time
#define MAX_FRAMES_IN_FLIGHT 2

namespace RHI
{
    class GraphicsCommandQueueVulkan;
    class ComputeCommandQueueVulkan;
    class CopyCommandQueueVulkan;

	struct VulkanLoaclSharedContext
	{
        // version
        uint32_t SdkVkApiVersion = VK_API_VERSION_1_0;
        uint32_t PhysicalDeviceApiVersion = VK_API_VERSION_1_0;

        // VMA allocator bound to the current VkDevice. It is created after the
        // logical device is ready and destroyed before vkDestroyDevice.
        VmaAllocator Allocator = VK_NULL_HANDLE;

        void CreateAllocator(VkPhysicalDevice physicalDevice, VkDevice device,
                            VkInstance instance, uint32_t apiVersion);
        void DestroyAllocator();

        void clear () {
			SdkVkApiVersion = VK_API_VERSION_1_0;
			PhysicalDeviceApiVersion = VK_API_VERSION_1_0;
        }
	};
    // Local Vulkan Shared Context Statement
	extern VulkanLoaclSharedContext SharedVulkanContextLoacl;

    class VULKANRHI_API DeviceVulkan : public Device
    {
    public:
        DeviceVulkan();
        ~DeviceVulkan() override;
        DeviceVulkan(const DeviceVulkan&) = delete;
        DeviceVulkan& operator=(const DeviceVulkan&) = delete;

        bool Initialize() override;
        void Shutdown() override;
        bool IsValid() const override;
        
        RHIType GetType() const override { return RHIType::Vulkan; }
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
        // TODO: Get shader model version from device shader model version.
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

        std::unique_ptr<GraphicsCommandQueueVulkan> m_GraphicsQueue;
        std::unique_ptr<ComputeCommandQueueVulkan>  m_ComputeQueue;
        std::unique_ptr<CopyCommandQueueVulkan>     m_CopyQueue;

        std::unique_ptr<DescriptorHeapVulkan> m_pStandardHeap;
        std::unique_ptr<DescriptorHeapVulkan> m_pSamplerHeap;
        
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

    class VULKANRHI_API SwapChainVulkan : public SwapChain
    {
    public:
        SwapChainVulkan();
        ~SwapChainVulkan() override;
        SwapChainVulkan(const SwapChainVulkan&) = delete;
        SwapChainVulkan& operator=(const SwapChainVulkan&) = delete;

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

        VkSurfaceFormatKHR ChooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats);
        VkPresentModeKHR ChooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes);
        VkExtent2D ChooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities);

        DeviceVulkan* m_pRHI = nullptr;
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
        std::array<VkSemaphore, MAX_FRAMES_IN_FLIGHT> m_ImageAvailableSemaphores;
        // We can record the commands needed for the next frame in advance while the GPU is working asynchronously,
        // so the GPU can start rendering the next frame right away without waiting for the CPU to finish.
        mutable uint32_t m_NextFenceIndex = 0;

        // Current available swap chain image index.
        uint32_t m_AvailableSwapChainImageIndex = 0;
    };

    class VULKANRHI_API ShaderCompilerBackendVulkan : public ShaderCompilerBackend
    {
    public:
        ShaderCompilerBackendVulkan() {};
        ~ShaderCompilerBackendVulkan() override { Shutdown(); };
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
