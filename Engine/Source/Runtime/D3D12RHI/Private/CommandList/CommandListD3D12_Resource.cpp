#include "CommandListD3D12.h"

namespace RHI
{
    void CommandListD3D12::CopyResource(RHIResource* pDstResource, RHIResource* pSrcResource)
    {
        if (pDstResource == nullptr || pSrcResource == nullptr)
            return;

        if (pDstResource->GetType() != RRT_Buffer || pSrcResource->GetType() != RRT_Buffer)
        {
            Core::ErrorCapture::Capture("CommandListD3D12::CopyResource: only buffer copy is supported");
            return;
        }

        ID3D12Resource* pDstBuffer = GetD3D12BufferResource(static_cast<RHIBuffer*>(pDstResource));
        ID3D12Resource* pSrcBuffer = GetD3D12BufferResource(static_cast<RHIBuffer*>(pSrcResource));
        if (pDstBuffer == nullptr || pSrcBuffer == nullptr)
        {
            Core::ErrorCapture::Capture("CommandListD3D12::CopyResource: buffer is not a D3D12 buffer");
            return;
        }

        m_pCommandList->CopyResource(pDstBuffer, pSrcBuffer);
    }

    void CommandListD3D12::CopyBufferRegion(RHIBuffer* pDstBuffer, uint64_t dstOffset, RHIBuffer* pSrcBuffer, uint64_t srcOffset, uint64_t numBytes)
    {
        if (pDstBuffer == nullptr || pSrcBuffer == nullptr)
            return;

        ID3D12Resource* pDstResource = GetD3D12BufferResource(pDstBuffer);
        ID3D12Resource* pSrcResource = GetD3D12BufferResource(pSrcBuffer);
        if (pDstResource == nullptr || pSrcResource == nullptr)
        {
            Core::ErrorCapture::Capture("CommandListD3D12::CopyBufferRegion: buffer is not a D3D12 buffer");
            return;
        }

        m_pCommandList->CopyBufferRegion(pDstResource, dstOffset, pSrcResource, srcOffset, numBytes);
    }
}