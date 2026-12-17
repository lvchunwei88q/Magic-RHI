#pragma once

#include "RHIResource.h"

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
     * @brief GPU memory heap for buffers and textures.
     *
     * Backend-neutral base class.
     */
    class RHI_API RHIMemoryHeap : public RHIResource
    {
    public:
        RHIMemoryHeap();
        ~RHIMemoryHeap() override;
    };
}
