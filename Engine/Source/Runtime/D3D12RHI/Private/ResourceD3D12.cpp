#include <Common/Checker.h>
#include "ResourceD3D12.h"

namespace RHI
{
    namespace
    {
        uint64_t ResolveBufferMapSize(const RHIBuffer& Buffer, uint64_t Offset, uint64_t Size)
        {
            const uint64_t BufferSize = Buffer.GetSize();
            ThrowIf(Offset > BufferSize, "Buffer map offset is outside the buffer");
            const uint64_t RemainingBytes = BufferSize - Offset;
            const uint64_t MapSize = Size == 0 ? RemainingBytes : Size;
            ThrowIf(MapSize > RemainingBytes, "Buffer map range is outside the buffer");
            return MapSize;
        }

        void ReleaseBufferResources(ComPtr<ID3D12Resource>& Resource, ComPtr<D3D12MA::Allocation>& Allocation)
        {
            // Release the resource before the allocation backing it.
            Resource.Reset();
            Allocation.Reset();
        }
    }

    // ==================================================== Buffer
    DefaultBufferD3D12::~DefaultBufferD3D12()
    {
        ReleaseBufferResources(m_pResource, m_Allocation);
    }

    UploadBufferD3D12::~UploadBufferD3D12()
    {
        ReleaseBufferResources(m_pResource, m_Allocation);
    }

    void* UploadBufferD3D12::MapWrite(uint64_t offset, uint64_t size)
    {
        ResolveBufferMapSize(*this, offset, size);

        // Upload buffers are write-only from the CPU's point of view.
        D3D12_RANGE readRange(0, 0);
        void* pData = nullptr;
        const HRESULT hr = m_pResource->Map(0, &readRange, &pData);
        if (FAILED(hr))
        {
            return nullptr;
        }
        return static_cast<uint8_t*>(pData) + offset;
    }

    void UploadBufferD3D12::UnmapWrite(uint64_t offset, uint64_t size)
    {
        const uint64_t mapSize = ResolveBufferMapSize(*this, offset, size);
        D3D12_RANGE writeRange(static_cast<SIZE_T>(offset), static_cast<SIZE_T>(offset + mapSize));
        m_pResource->Unmap(0, &writeRange);
    }

    ReadbackBufferD3D12::~ReadbackBufferD3D12()
    {
        ReleaseBufferResources(m_pResource, m_Allocation);
    }

    const void* ReadbackBufferD3D12::MapRead(uint64_t offset, uint64_t size)
    {
        const uint64_t mapSize = ResolveBufferMapSize(*this, offset, size);

        D3D12_RANGE readRange(static_cast<SIZE_T>(offset), static_cast<SIZE_T>(offset + mapSize));
        void* pData = nullptr;
        const HRESULT hr = m_pResource->Map(0, &readRange, &pData);
        if (FAILED(hr))
        {
            return nullptr;
        }
        return static_cast<const uint8_t*>(pData) + offset;
    }

    void ReadbackBufferD3D12::UnmapRead(uint64_t offset, uint64_t size)
    {
        (void)offset;
        (void)size;

        // Readback buffers are never written by the CPU.
        D3D12_RANGE writeRange(0, 0);
        m_pResource->Unmap(0, &writeRange);
    }

    // Resolve the native resource of any typed D3D12 buffer.
    ID3D12Resource* GetD3D12BufferResource(const RHIBuffer* Buffer)
    {
        if (Buffer == nullptr)
        {
            return nullptr;
        }

        switch (Buffer->GetMemoryType())
        {
        case RHIMemoryHeapType::Default:
            if (const auto* DxBuffer = dynamic_cast<const DefaultBufferD3D12*>(Buffer))
            {
                return DxBuffer->GetResource();
            }
            break;
        case RHIMemoryHeapType::Upload:
            if (const auto* DxBuffer = dynamic_cast<const UploadBufferD3D12*>(Buffer))
            {
                return DxBuffer->GetResource();
            }
            break;
        case RHIMemoryHeapType::Readback:
            if (const auto* DxBuffer = dynamic_cast<const ReadbackBufferD3D12*>(Buffer))
            {
                return DxBuffer->GetResource();
            }
            break;
        }
        return nullptr;
    }

    // ==================================================== TextureD3D12
    TextureD3D12::~TextureD3D12()
    {
        // Release the resource before the allocation backing it.
        m_pResource.Reset();
        m_Allocation.Reset();
    }

    uint64_t TextureD3D12::GetSize() const
    {
        return GetTextureSizeInBytes(GetDesc());
    }

    // ==================================================== View
    RenderTargetViewD3D12::~RenderTargetViewD3D12()
    {
        if (m_SlotPool != nullptr && m_Slot.IsValid())
        {
            m_SlotPool->Free(m_Slot);
            m_Slot = {};
        }
    }

    DepthStencilViewD3D12::~DepthStencilViewD3D12()
    {
        if (m_SlotPool != nullptr && m_Slot.IsValid())
        {
            m_SlotPool->Free(m_Slot);
            m_Slot = {};
        }
    }
}