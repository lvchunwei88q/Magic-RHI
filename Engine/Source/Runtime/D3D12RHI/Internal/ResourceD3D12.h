#pragma once
#include "d3dx12.h"
#include <CoreMinimal.h>
#include <d3d12.h>
#include <Common/Checker.h>
#include <RHIResource.h>
#include <D3D12MemAlloc.h>
#include "ViewDescriptorPoolD3D12.h"
#include <wrl.h> // ComPtr
using Microsoft::WRL::ComPtr;

namespace RHI
{
    // ==================================================== Buffer
    class DefaultBufferD3D12 : public RHIDefaultBuffer
    {
    public:
        DefaultBufferD3D12(ID3D12Resource* pResource,
                           D3D12MA::Allocation* pAllocation,
                           const BufferDesc& InDesc,
                           ID3D12Device* InDevice)
            : RHIDefaultBuffer(InDesc)
            , m_pResource(pResource)
            , m_Allocation(pAllocation)
            , m_Device(InDevice)
        {
        }

        ~DefaultBufferD3D12() override;

        ID3D12Resource* GetResource() const { return m_pResource.Get(); }

    private:
        ComPtr<ID3D12Resource>      m_pResource;
        ComPtr<D3D12MA::Allocation> m_Allocation;
        ID3D12Device* m_Device;
    };

    class UploadBufferD3D12 : public RHIUploadBuffer
    {
    public:
        UploadBufferD3D12(ID3D12Resource* pResource,
                          D3D12MA::Allocation* pAllocation,
                          const BufferDesc& InDesc,
                          ID3D12Device* InDevice)
            : RHIUploadBuffer(InDesc)
            , m_pResource(pResource)
            , m_Allocation(pAllocation)
            , m_Device(InDevice)
        {
        }

        ~UploadBufferD3D12() override;

        ID3D12Resource* GetResource() const { return m_pResource.Get(); }

        void* MapWrite(uint64_t offset = 0, uint64_t size = 0) override;
        void UnmapWrite(uint64_t offset = 0, uint64_t size = 0) override;

    private:
        ComPtr<ID3D12Resource>      m_pResource;
        ComPtr<D3D12MA::Allocation> m_Allocation;
        ID3D12Device* m_Device;
    };

    class ReadbackBufferD3D12 : public RHIReadbackBuffer
    {
    public:
        ReadbackBufferD3D12(ID3D12Resource* pResource,
                            D3D12MA::Allocation* pAllocation,
                            const BufferDesc& InDesc,
                            ID3D12Device* InDevice)
            : RHIReadbackBuffer(InDesc)
            , m_pResource(pResource)
            , m_Allocation(pAllocation)
            , m_Device(InDevice)
        {
        }

        ~ReadbackBufferD3D12() override;

        ID3D12Resource* GetResource() const { return m_pResource.Get(); }

        const void* MapRead(uint64_t offset = 0, uint64_t size = 0) override;
        void UnmapRead(uint64_t offset = 0, uint64_t size = 0) override;

    private:
        ComPtr<ID3D12Resource>      m_pResource;
        ComPtr<D3D12MA::Allocation> m_Allocation;
        ID3D12Device* m_Device;
    };

    // Resolve the native resource of any typed D3D12 buffer.
    ID3D12Resource* GetD3D12BufferResource(const RHIBuffer* Buffer);

    class TextureD3D12 : public RHITexture
    {
    public:
        TextureD3D12(ID3D12Resource* pResource,
                     D3D12MA::Allocation* pAllocation,
                     const TextureDesc& desc)
            : RHITexture(desc)
            , m_pResource(pResource)
            , m_Allocation(pAllocation)
        {
        }

        ~TextureD3D12() override;

        uint64_t GetSize() const override;

        ID3D12Resource* GetResource() const { return m_pResource.Get(); }

    private:
        ComPtr<ID3D12Resource>      m_pResource;
        ComPtr<D3D12MA::Allocation> m_Allocation;
    };

    // ==================================================== View
    class RenderTargetViewD3D12 : public RHIRenderTargetView
    {
    public:
        RenderTargetViewD3D12(D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle, uint32_t width, uint32_t height,
            RHITextureFormat format, RHIImageAspect aspect, bool bSwapChainBackBuffer = false)
            : RHIRenderTargetView(width, height, format, aspect, bSwapChainBackBuffer)
            , m_CPUHandle(cpuHandle) {}

        RenderTargetViewD3D12(const ViewDescriptorSlotD3D12& slot, ViewDescriptorPoolD3D12* slotPool,
            uint32_t width, uint32_t height, RHITextureFormat format, RHIImageAspect aspect)
            : RHIRenderTargetView(width, height, format, aspect)
            , m_CPUHandle(slot.CPUHandle)
            , m_Slot(slot)
            , m_SlotPool(slotPool) {}

        ~RenderTargetViewD3D12() override;

        const D3D12_CPU_DESCRIPTOR_HANDLE* GetCPUDescriptorHandle() const { return &m_CPUHandle; }

    private:
        D3D12_CPU_DESCRIPTOR_HANDLE m_CPUHandle;
        ViewDescriptorSlotD3D12 m_Slot;
        ViewDescriptorPoolD3D12* m_SlotPool = nullptr;
    };

    class DepthStencilViewD3D12 : public RHIDepthStencilView
    {
    public:
        DepthStencilViewD3D12(D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle, uint32_t width, uint32_t height,
            RHITextureFormat format, RHIImageAspect aspect)
            : RHIDepthStencilView(width, height, format, aspect)
            , m_CPUHandle(cpuHandle) {}

        DepthStencilViewD3D12(const ViewDescriptorSlotD3D12& slot, ViewDescriptorPoolD3D12* slotPool,
            uint32_t width, uint32_t height, RHITextureFormat format, RHIImageAspect aspect)
            : RHIDepthStencilView(width, height, format, aspect)
            , m_CPUHandle(slot.CPUHandle)
            , m_Slot(slot)
            , m_SlotPool(slotPool) {}

        ~DepthStencilViewD3D12() override;

        const D3D12_CPU_DESCRIPTOR_HANDLE* GetCPUDescriptorHandle() const { return &m_CPUHandle; }

    private:
        D3D12_CPU_DESCRIPTOR_HANDLE m_CPUHandle;
        ViewDescriptorSlotD3D12 m_Slot;
        ViewDescriptorPoolD3D12* m_SlotPool = nullptr;
    };

    // ==================================================== Shader
    class VertexShaderD3D12 : public RHIVertexShader
    {
    public:
        VertexShaderD3D12(const std::vector<uint8_t>& bytecode) : m_Bytecode(bytecode) {}
        ~VertexShaderD3D12() override = default;
        const std::vector<uint8_t>& GetBytecode() const { return m_Bytecode; }
    private:
        std::vector<uint8_t> m_Bytecode;
    };

    class PixelShaderD3D12 : public RHIPixelShader
    {
    public:
        PixelShaderD3D12(const std::vector<uint8_t>& bytecode) : m_Bytecode(bytecode) {}
        ~PixelShaderD3D12() override = default;
        const std::vector<uint8_t>& GetBytecode() const { return m_Bytecode; }
    private:
        std::vector<uint8_t> m_Bytecode;
    };

    class GeometryShaderD3D12 : public RHIGeometryShader
    {
    public:
        GeometryShaderD3D12(const std::vector<uint8_t>& bytecode) : m_Bytecode(bytecode) {}
        ~GeometryShaderD3D12() override = default;
        const std::vector<uint8_t>& GetBytecode() const { return m_Bytecode; }
    private:
        std::vector<uint8_t> m_Bytecode;
    };

    class HullShaderD3D12 : public RHIHullShader
    {
    public:
        HullShaderD3D12(const std::vector<uint8_t>& bytecode) : m_Bytecode(bytecode) {}
        ~HullShaderD3D12() override = default;
        const std::vector<uint8_t>& GetBytecode() const { return m_Bytecode; }
    private:
        std::vector<uint8_t> m_Bytecode;
    };

    class DomainShaderD3D12 : public RHIDomainShader
    {
    public:
        DomainShaderD3D12(const std::vector<uint8_t>& bytecode) : m_Bytecode(bytecode) {}
        ~DomainShaderD3D12() override = default;
        const std::vector<uint8_t>& GetBytecode() const { return m_Bytecode; }
    private:
        std::vector<uint8_t> m_Bytecode;
    };

    class ComputeShaderD3D12 : public RHIComputeShader
    {
    public:
        ComputeShaderD3D12(const std::vector<uint8_t>& bytecode) : m_Bytecode(bytecode) {}
        ~ComputeShaderD3D12() override = default;
        const std::vector<uint8_t>& GetBytecode() const { return m_Bytecode; }
    private:
        std::vector<uint8_t> m_Bytecode;
    };
}
