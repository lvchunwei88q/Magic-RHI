#include "RHIViewDescriptorPoolD3D12.h"

#include <Common/Checker.h>
#include <CoreMinimal.h>
#include "d3dx12.h"

#include <string>

namespace RHI
{
    namespace
    {
        const char* GetViewDescriptorHeapName(D3D12_DESCRIPTOR_HEAP_TYPE HeapType)
        {
            switch (HeapType)
            {
            case D3D12_DESCRIPTOR_HEAP_TYPE_RTV: return "RTV";
            case D3D12_DESCRIPTOR_HEAP_TYPE_DSV: return "DSV";
            default:                             return "unknown";
            }
        }

        bool IsViewDescriptorHeapType(D3D12_DESCRIPTOR_HEAP_TYPE HeapType)
        {
            return HeapType == D3D12_DESCRIPTOR_HEAP_TYPE_RTV || HeapType == D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        }
    }

    ViewDescriptorPoolD3D12::ViewDescriptorPoolD3D12(ID3D12Device* InDevice,
                                                     D3D12_DESCRIPTOR_HEAP_TYPE InHeapType,
                                                     uint32_t InChunkCapacity)
        : m_Device(InDevice)
        , m_HeapType(InHeapType)
        , m_ChunkCapacity(InChunkCapacity == 0 ? DefaultChunkCapacity : InChunkCapacity)
    {
    }

    bool ViewDescriptorPoolD3D12::Allocate(ViewDescriptorSlotD3D12& OutSlot)
    {
        OutSlot = ViewDescriptorSlotD3D12{};

        if (m_Device == nullptr || !IsViewDescriptorHeapType(m_HeapType))
        {
            Core::ErrorCapture::Capture("ViewDescriptorPoolD3D12: descriptor pool is not initialized");
            return false;
        }

        for (uint32_t ChunkIndex = 0; ChunkIndex < static_cast<uint32_t>(m_Chunks.size()); ++ChunkIndex)
        {
            Chunk& CurrentChunk = m_Chunks[ChunkIndex];
            if (CurrentChunk.FreeSlots.empty())
            {
                continue;
            }

            const uint32_t SlotIndex = CurrentChunk.FreeSlots.back();
            CurrentChunk.FreeSlots.pop_back();
            CurrentChunk.SlotInUse[SlotIndex] = 1;

            CD3DX12_CPU_DESCRIPTOR_HANDLE Handle(CurrentChunk.CPUStart);
            Handle.Offset(SlotIndex, CurrentChunk.DescriptorSize);

            OutSlot.HeapType = m_HeapType;
            OutSlot.ChunkIndex = ChunkIndex;
            OutSlot.SlotIndex = SlotIndex;
            OutSlot.CPUHandle = Handle;
            return true;
        }

        if (!CreateChunk())
        {
            return false;
        }

        // A fresh chunk has every slot free, so take its last free slot directly.
        Chunk& NewChunk = m_Chunks.back();
        const uint32_t ChunkIndex = static_cast<uint32_t>(m_Chunks.size() - 1);
        const uint32_t SlotIndex = NewChunk.FreeSlots.back();
        NewChunk.FreeSlots.pop_back();
        NewChunk.SlotInUse[SlotIndex] = 1;

        CD3DX12_CPU_DESCRIPTOR_HANDLE Handle(NewChunk.CPUStart);
        Handle.Offset(SlotIndex, NewChunk.DescriptorSize);

        OutSlot.HeapType = m_HeapType;
        OutSlot.ChunkIndex = ChunkIndex;
        OutSlot.SlotIndex = SlotIndex;
        OutSlot.CPUHandle = Handle;
        return true;
    }

    void ViewDescriptorPoolD3D12::Free(const ViewDescriptorSlotD3D12& Slot)
    {
        if (!Slot.IsValid())
        {
            Core::ErrorCapture::Capture("ViewDescriptorPoolD3D12: cannot free an invalid descriptor slot");
            return;
        }

        if (Slot.HeapType != m_HeapType)
        {
            Core::ErrorCapture::Capture(std::string("ViewDescriptorPoolD3D12: slot belongs to a ") +
                GetViewDescriptorHeapName(Slot.HeapType) + " heap, not a " +
                GetViewDescriptorHeapName(m_HeapType) + " heap");
            return;
        }

        if (Slot.ChunkIndex >= m_Chunks.size())
        {
            Core::ErrorCapture::Capture("ViewDescriptorPoolD3D12: descriptor slot chunk index is out of range");
            return;
        }

        Chunk& CurrentChunk = m_Chunks[Slot.ChunkIndex];
        if (Slot.SlotIndex >= m_ChunkCapacity)
        {
            Core::ErrorCapture::Capture("ViewDescriptorPoolD3D12: descriptor slot index is out of range");
            return;
        }

        CD3DX12_CPU_DESCRIPTOR_HANDLE ExpectedHandle(CurrentChunk.CPUStart);
        ExpectedHandle.Offset(Slot.SlotIndex, CurrentChunk.DescriptorSize);
        if (Slot.CPUHandle.ptr != ExpectedHandle.ptr)
        {
            Core::ErrorCapture::Capture("ViewDescriptorPoolD3D12: descriptor handle does not match its slot");
            return;
        }

        if (CurrentChunk.SlotInUse[Slot.SlotIndex] == 0)
        {
            Core::ErrorCapture::Capture("ViewDescriptorPoolD3D12: descriptor slot is already free");
            return;
        }

        CurrentChunk.SlotInUse[Slot.SlotIndex] = 0;
        CurrentChunk.FreeSlots.push_back(Slot.SlotIndex);
    }

    bool ViewDescriptorPoolD3D12::CreateChunk()
    {
        D3D12_DESCRIPTOR_HEAP_DESC HeapDesc{};
        HeapDesc.Type = m_HeapType;
        HeapDesc.NumDescriptors = m_ChunkCapacity;
        HeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        HeapDesc.NodeMask = 0;

        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> Heap;
        const HRESULT Result = m_Device->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(Heap.GetAddressOf()));
        if (FAILED(Result))
        {
            Core::ErrorCapture::Capture(std::string("ViewDescriptorPoolD3D12: failed to create ") +
                GetViewDescriptorHeapName(m_HeapType) + " descriptor heap (" + HrToString(Result) + ")");
            return false;
        }

        Chunk NewChunk;
        NewChunk.Heap = Heap;
        NewChunk.DescriptorSize = m_Device->GetDescriptorHandleIncrementSize(m_HeapType);
        NewChunk.CPUStart = Heap->GetCPUDescriptorHandleForHeapStart();
        NewChunk.SlotInUse.assign(m_ChunkCapacity, 0);
        NewChunk.FreeSlots.reserve(m_ChunkCapacity);
        // Fill the free list in descending order so pop_back() hands out slot 0 first.
        for (uint32_t Index = m_ChunkCapacity; Index > 0; --Index)
        {
            NewChunk.FreeSlots.push_back(Index - 1);
        }

        m_Chunks.push_back(std::move(NewChunk));
        return true;
    }
}