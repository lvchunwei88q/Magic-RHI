#pragma once

#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>
#include <Common/Checker.h>
#include <RHIResource.h>
#include <vector>

namespace RHI
{
    // ==================================================== Buffer
    class DefaultBufferVulkan : public RHIDefaultBuffer
    {
    public:
        DefaultBufferVulkan(VkBuffer buffer,
                            VmaAllocation allocation,
                            VmaAllocator allocator,
                            const BufferDesc& desc,
                            const VkDevice* device)
            : RHIDefaultBuffer(desc)
            , m_Buffer(buffer)
            , m_Allocation(allocation)
            , m_Allocator(allocator)
            , m_Device(device)
        {
        }

        ~DefaultBufferVulkan() override;

        VkBuffer GetBuffer() const { return m_Buffer; }

    private:
        VkDevice GetDevice() const { return *m_Device; }
    private:
        VkBuffer m_Buffer;
        VmaAllocation m_Allocation = VK_NULL_HANDLE;
        VmaAllocator m_Allocator = VK_NULL_HANDLE;
        const VkDevice* m_Device;
    };

    class UploadBufferVulkan : public RHIUploadBuffer
    {
    public:
        UploadBufferVulkan(VkBuffer buffer,
                           VmaAllocation allocation,
                           VmaAllocator allocator,
                           const BufferDesc& desc,
                           const VkDevice* device)
            : RHIUploadBuffer(desc)
            , m_Buffer(buffer)
            , m_Allocation(allocation)
            , m_Allocator(allocator)
            , m_Device(device)
        {
        }

        ~UploadBufferVulkan() override;

        VkBuffer GetBuffer() const { return m_Buffer; }

        void* MapWrite(uint64_t offset = 0, uint64_t size = 0) override;
        void UnmapWrite(uint64_t offset = 0, uint64_t size = 0) override;

    private:
        VkDevice GetDevice() const { return *m_Device; }
    private:
        VkBuffer m_Buffer;
        VmaAllocation m_Allocation = VK_NULL_HANDLE;
        VmaAllocator m_Allocator = VK_NULL_HANDLE;
        const VkDevice* m_Device;
        void* m_MappedData = nullptr;
    };

    class ReadbackBufferVulkan : public RHIReadbackBuffer
    {
    public:
        ReadbackBufferVulkan(VkBuffer buffer,
                             VmaAllocation allocation,
                             VmaAllocator allocator,
                             const BufferDesc& desc,
                             const VkDevice* device)
            : RHIReadbackBuffer(desc)
            , m_Buffer(buffer)
            , m_Allocation(allocation)
            , m_Allocator(allocator)
            , m_Device(device)
        {
        }

        ~ReadbackBufferVulkan() override;

        VkBuffer GetBuffer() const { return m_Buffer; }

        const void* MapRead(uint64_t offset = 0, uint64_t size = 0) override;
        void UnmapRead(uint64_t offset = 0, uint64_t size = 0) override;

    private:
        VkDevice GetDevice() const { return *m_Device; }
    private:
        VkBuffer m_Buffer;
        VmaAllocation m_Allocation = VK_NULL_HANDLE;
        VmaAllocator m_Allocator = VK_NULL_HANDLE;
        const VkDevice* m_Device;
        void* m_MappedData = nullptr;
    };

    // Resolve the native handle of any typed Vulkan buffer.
    VkBuffer GetVulkanBufferHandle(const RHIBuffer* Buffer);

    // ==================================================== Texture
    class TextureVulkan : public RHITexture
    {
    public:
        struct VkTextureClassConfig
        {
            // Indicates whether the TextureVulkan class should destroy the VkImage when destructed.
            // Set to false if the swap chain manages the image memory.
            bool DeconstructingDestructionImages = true;
        };

        TextureVulkan(VkImage image,
                      VmaAllocation allocation,
                      VmaAllocator allocator,
                      VkFormat format,
                      const TextureDesc& desc,
                      const VkTextureClassConfig& config,
                      const VkDevice* device)
            : RHITexture(desc)
            , m_Format(format)
            , m_Image(image)
            , m_Allocation(allocation)
            , m_Allocator(allocator)
            , m_Device(device)
            , m_Config(config)
        {
        }
        ~TextureVulkan() override;

        uint64_t GetSize() const override;

        VkImage GetImage() const { return m_Image; }
        /**
         * @brief The native format. Named differently from RHITexture::GetFormat(), which returns
         * the public RHITextureFormat and cannot be overloaded on return type alone.
         */
        VkFormat GetVkFormat() const { return m_Format; }

    private:
        VkDevice GetDevice() const { return *m_Device; }
    private:
        VkDescriptorType m_DescriptorType = VK_DESCRIPTOR_TYPE_MAX_ENUM;
        VkFormat m_Format = VK_FORMAT_UNDEFINED;
        VkImage m_Image;
        VmaAllocation m_Allocation = VK_NULL_HANDLE;
        VmaAllocator m_Allocator = VK_NULL_HANDLE;
        const VkDevice* m_Device;
        VkTextureClassConfig m_Config;
    };

    // ==================================================== View
    class RenderTargetViewVulkan : public RHIRenderTargetView
    {
    public:
        RenderTargetViewVulkan(VkImageView imageView, uint32_t width, uint32_t height, const VkDevice* device,
            RHITextureFormat format, RHIImageAspect aspect, bool bSwapChainBackBuffer = false)
            : RHIRenderTargetView(width, height, format, aspect, bSwapChainBackBuffer)
            , m_ImageView(imageView)
            , m_Device(device) {}
        ~RenderTargetViewVulkan() override;

        VkImageView GetImageView() const { return m_ImageView; }

    private:
        VkDevice GetDevice() const { return *m_Device; }
    private:
        VkDescriptorType m_DescriptorType = VK_DESCRIPTOR_TYPE_MAX_ENUM;
        VkImageView m_ImageView;
        const VkDevice* m_Device;
    };

    class DepthStencilViewVulkan : public RHIDepthStencilView
    {
    public:
        DepthStencilViewVulkan(VkImageView imageView, uint32_t width, uint32_t height, const VkDevice* device,
            RHITextureFormat format, RHIImageAspect aspect)
            : RHIDepthStencilView(width, height, format, aspect)
            , m_ImageView(imageView)
            , m_Device(device) {}
        ~DepthStencilViewVulkan() override;

        VkImageView GetImageView() const { return m_ImageView; }

    private:
        VkDevice GetDevice() const { return *m_Device; }
    private:
        VkDescriptorType m_DescriptorType = VK_DESCRIPTOR_TYPE_MAX_ENUM;
        VkImageView m_ImageView;
        const VkDevice* m_Device;
    };

    // ==================================================== Shader
    class VertexShaderVulkan : public RHIVertexShader
    {
    public:
        VertexShaderVulkan(const VkDevice* device, VkShaderModule ShaderModule, std::string EntryPoint, const std::vector<uint32_t>& spirv) 
        : m_Device (device), VS_Module (ShaderModule), EntryPoint(EntryPoint)
            , m_SPIRV (spirv)
        {}
        ~VertexShaderVulkan () override {
            // Parameter (device,ShaderModule,Allocator)
            if(VS_Module && m_Device){
                vkDestroyShaderModule (*m_Device, VS_Module, nullptr);
            }
        };
        const std::vector<uint32_t>& GetSPIRV() const { return m_SPIRV; }
        const VkShaderModule& GetShaderModule () const { return VS_Module; }
        const std::string& GetEntryPoint () const { return EntryPoint; }
    private:
        // device ref
        const VkDevice* m_Device;
        VkShaderModule VS_Module;
        std::string EntryPoint = "main";
        std::vector<uint32_t> m_SPIRV;
    };

    class PixelShaderVulkan : public RHIPixelShader
    {
    public:
        PixelShaderVulkan(const VkDevice* device, VkShaderModule ShaderModule, std::string EntryPoint, const std::vector<uint32_t>& spirv) 
        : m_Device (device), PS_Module (ShaderModule), EntryPoint(EntryPoint)
            , m_SPIRV (spirv)
        {}
        ~PixelShaderVulkan () override {
            // Parameter (device,ShaderModule,Allocator)
            if (PS_Module && m_Device) {
                vkDestroyShaderModule (*m_Device, PS_Module, nullptr);
            }
        };
        const std::vector<uint32_t>& GetSPIRV () const { return m_SPIRV; }
        const VkShaderModule& GetShaderModule () const { return PS_Module; }
        const std::string& GetEntryPoint () const { return EntryPoint; }
    private:
        // device ref
        const VkDevice* m_Device;
        VkShaderModule PS_Module;
        std::string EntryPoint = "main";
        std::vector<uint32_t> m_SPIRV;
    };

    class GeometryShaderVulkan : public RHIGeometryShader
    {
    public:
        GeometryShaderVulkan(const VkDevice* device, VkShaderModule ShaderModule, std::string EntryPoint, const std::vector<uint32_t>& spirv) 
        : m_Device (device), GS_Module (ShaderModule), EntryPoint(EntryPoint)
            , m_SPIRV (spirv)
        {}
        ~GeometryShaderVulkan() override {
            // Parameter (device,ShaderModule,Allocator)
            if (GS_Module && m_Device) {
                vkDestroyShaderModule (*m_Device, GS_Module, nullptr);
            }
        };
        const std::vector<uint32_t>& GetSPIRV () const { return m_SPIRV; }
        const VkShaderModule& GetShaderModule () const { return GS_Module; }
        const std::string& GetEntryPoint () const { return EntryPoint; }
    private:
        // device ref
        const VkDevice* m_Device;
        VkShaderModule GS_Module;
        std::string EntryPoint = "main";
        std::vector<uint32_t> m_SPIRV;
    };

    class HullShaderVulkan : public RHIHullShader
    {
    public:
        HullShaderVulkan(const VkDevice* device, VkShaderModule ShaderModule, std::string EntryPoint, const std::vector<uint32_t>& spirv) 
        : m_Device (device), HS_Module (ShaderModule), EntryPoint(EntryPoint)
            , m_SPIRV (spirv)
        {}
        ~HullShaderVulkan() override {
            // Parameter (device,ShaderModule,Allocator)
            if (HS_Module && m_Device) {
                vkDestroyShaderModule (*m_Device, HS_Module, nullptr);
            }
        };
        const std::vector<uint32_t>& GetSPIRV () const { return m_SPIRV; }
        const VkShaderModule& GetShaderModule () const { return HS_Module; }
        const std::string& GetEntryPoint () const { return EntryPoint; }
    private:
        // device ref
        const VkDevice* m_Device;
        VkShaderModule HS_Module;
        std::string EntryPoint = "main";
        std::vector<uint32_t> m_SPIRV;
    };

    class DomainShaderVulkan : public RHIDomainShader
    {
    public:
        DomainShaderVulkan(const VkDevice* device, VkShaderModule ShaderModule, std::string EntryPoint, const std::vector<uint32_t>& spirv) 
        : m_Device (device), DS_Module (ShaderModule), EntryPoint(EntryPoint)
            , m_SPIRV (spirv)
        {}
        ~DomainShaderVulkan() override {
            // Parameter (device,ShaderModule,Allocator)
            if (DS_Module && m_Device) {
                vkDestroyShaderModule (*m_Device, DS_Module, nullptr);
            }
        };
        const std::vector<uint32_t>& GetSPIRV () const { return m_SPIRV; }
        const VkShaderModule& GetShaderModule () const { return DS_Module; }
        const std::string& GetEntryPoint () const { return EntryPoint; }
    private:
        // device ref
        const VkDevice* m_Device;
        VkShaderModule DS_Module;
        std::string EntryPoint = "main";
        std::vector<uint32_t> m_SPIRV;
    };

    class ComputeShaderVulkan : public RHIComputeShader
    {
    public:
        ComputeShaderVulkan(const VkDevice* device, VkShaderModule ShaderModule, std::string EntryPoint, const std::vector<uint32_t>& spirv) 
        : m_Device (device), CS_Module (ShaderModule), EntryPoint(EntryPoint)
            , m_SPIRV (spirv)
        {}
        ~ComputeShaderVulkan() override {
            // Parameter (device,ShaderModule,Allocator)
            if (CS_Module && m_Device) {
                vkDestroyShaderModule (*m_Device, CS_Module, nullptr);
            }
        };
        const std::vector<uint32_t>& GetSPIRV () const { return m_SPIRV; }
        const VkShaderModule& GetShaderModule () const { return CS_Module; }
        const std::string& GetEntryPoint () const { return EntryPoint; }
    private:
        // device ref
        const VkDevice* m_Device;
        VkShaderModule CS_Module;
        std::string EntryPoint = "main";
        std::vector<uint32_t> m_SPIRV;
    };
}
