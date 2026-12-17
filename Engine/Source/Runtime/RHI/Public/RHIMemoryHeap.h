#pragma once

#include "RHIResource.h"

namespace RHI
{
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
