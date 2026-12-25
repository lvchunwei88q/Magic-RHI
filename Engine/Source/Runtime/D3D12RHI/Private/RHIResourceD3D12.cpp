#include <Common/Checker.h>
#include "RHIResourceD3D12.h"

namespace RHI
{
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

    // ==================================================== BufferD3D12
    BufferD3D12::~BufferD3D12()
    {
        // Release the resource before the allocation backing it.
        m_pResource.Reset();
        m_Allocation.Reset();
    }

    void* BufferD3D12::Map()
    {
        if (GetMemoryType() == RHIMemoryHeapType::Default)
        {
#if RHI_ENABLE_RESOURCE_INFO
            ThrowErrorMessage("Failed to map default buffer");
#endif
            Core::ErrorCapture::Capture("Failed to map default buffer");
            return nullptr;
        }

        void* pData = nullptr;

        // In D3D12, the driver handles cache coherency automatically when you Map the resource.
        // You just need to specify a non-empty readRange (size > 0) to tell the driver which part you intend to read.
        D3D12_RANGE readRange(0, GetMemoryType() == RHIMemoryHeapType::Readback
            ? static_cast<SIZE_T>(GetSize()) : 0);
        HRESULT hr = m_pResource->Map(0, &readRange, &pData);
        if (FAILED(hr))
        {
            return nullptr;
        }
        return pData;
    }

    void BufferD3D12::Unmap()
    {
        if (GetMemoryType() == RHIMemoryHeapType::Default)
        {
#if RHI_ENABLE_RESOURCE_INFO
            ThrowErrorMessage("Failed to unmap default buffer");
#endif
            Core::ErrorCapture::Capture("Failed to unmap default buffer");
            return;
        }

        D3D12_RANGE writeRange(0, 0);
        m_pResource->Unmap(0, &writeRange);
    }
}