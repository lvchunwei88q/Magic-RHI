#pragma once

#include <d3d12.h>
#include <wrl/client.h>
#include <cstdint>
#include <vector>

namespace RHI
{
    /**
     * @brief RTV/DSV descriptor slot.
     *
     * Records the heap type, chunk index, slot index and the matching D3D12 CPU descriptor handle.
     * View creation writes the descriptor into that handle, and view destruction returns the slot
     * to the owning descriptor pool.
     */
    struct ViewDescriptorSlotD3D12
    {
        D3D12_DESCRIPTOR_HEAP_TYPE HeapType = D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES;
        uint32_t ChunkIndex = UINT32_MAX;
        uint32_t SlotIndex = UINT32_MAX;
        D3D12_CPU_DESCRIPTOR_HANDLE CPUHandle = {};

        bool IsValid() const
        {
            return HeapType != D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES
                && ChunkIndex != UINT32_MAX
                && SlotIndex != UINT32_MAX
                && CPUHandle.ptr != 0;
        }
    };

    /**
     * @brief D3D12 RTV/DSV descriptor pool.
     *
     * RTV/DSV use independent non-shader-visible descriptor heaps and do not consume
     * RHIDescriptorHeap quota. Each chunk is a fixed-capacity heap of one type; when a chunk runs
     * out of free slots a new chunk is created on demand, so the number of views is not limited
     * by a single heap's capacity.
     */
    class ViewDescriptorPoolD3D12
    {
    public:
        static constexpr uint32_t DefaultChunkCapacity = 256;

        ViewDescriptorPoolD3D12(ID3D12Device* InDevice, D3D12_DESCRIPTOR_HEAP_TYPE InHeapType,
                                uint32_t InChunkCapacity = DefaultChunkCapacity);
        ~ViewDescriptorPoolD3D12() = default;

        ViewDescriptorPoolD3D12(const ViewDescriptorPoolD3D12&) = delete;
        ViewDescriptorPoolD3D12& operator=(const ViewDescriptorPoolD3D12&) = delete;

        bool Allocate(ViewDescriptorSlotD3D12& OutSlot);
        void Free(const ViewDescriptorSlotD3D12& Slot);

        uint32_t GetChunkCount() const { return static_cast<uint32_t>(m_Chunks.size()); }
        uint32_t GetChunkCapacity() const { return m_ChunkCapacity; }

    private:
        struct Chunk
        {
            Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> Heap;
            UINT DescriptorSize = 0;
            D3D12_CPU_DESCRIPTOR_HANDLE CPUStart = {};
            std::vector<uint32_t> FreeSlots;
            std::vector<uint8_t> SlotInUse;
        };

        bool CreateChunk();

        ID3D12Device* m_Device = nullptr;
        D3D12_DESCRIPTOR_HEAP_TYPE m_HeapType = D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES;
        uint32_t m_ChunkCapacity = DefaultChunkCapacity;
        std::vector<Chunk> m_Chunks;
    };
}