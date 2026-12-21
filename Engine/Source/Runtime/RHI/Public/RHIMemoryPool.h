#pragma once

#include "Common/RHIResourceBase.h"

#include <cstdint>

namespace RHI
{
    /**
     * @brief Memory heap type, determining memory location and CPU/GPU access.
     */
    enum class RHIMemoryHeapType : uint8_t
    {
        /// Default heap (GPU-local video memory): not CPU-accessible; GPU read/write.
        Default,

        /// Upload heap (CPU upload): CPU-writable; GPU-readable.
        Upload,

        /// Readback heap (CPU readback): CPU-readable; the GPU writes into it (or uses it as a copy destination).
        Readback
    };

    /**
     * @brief Describes how an explicit memory pool/heap allocates its underlying blocks.
     *
     * A pool groups allocations that share the same memory type and block growth policy.
     * The backend translates these values into a VmaPool / D3D12MA pool description.
     */
    struct RHIPoolDesc
    {
        /// Memory domain and CPU/GPU access of every block in the pool.
        RHIMemoryHeapType MemoryType = RHIMemoryHeapType::Default;

        /// Size in bytes of a single backing block. A value of 0 lets the backend choose its default.
        uint64_t BlockSize = 0;

        /// Minimum number of blocks kept allocated for the pool.
        uint32_t MinBlockCount = 0;

        /// Maximum number of blocks the pool may grow to. 0 means no explicit upper limit.
        uint32_t MaxBlockCount = 0;

        /// Reserved creation flags. No flag bits are defined yet.
        uint32_t Flags = 0;
    };

    /**
     * @brief GPU memory pool for buffers and textures.
     *
     * Backend-neutral base class.
     */
    class RHI_API RHIMemoryPool : public RHIResource
    {
    public:
        RHIMemoryPool(const RHIPoolDesc& InDesc);
        ~RHIMemoryPool() override;

        RHIMemoryHeapType GetMemoryHeapType() const { return m_MemoryType; }

        /**
         * @brief Get the size of a single block in the pool; 0 means the backend chooses its default.
         */
        uint64_t GetBlockSize() const { return m_BlockSize; }

    protected:
        RHIMemoryHeapType m_MemoryType = RHIMemoryHeapType::Default;

        // Size of a single memory block (RHIPoolDesc::BlockSize).
        uint64_t m_BlockSize = 0;
    };
}
