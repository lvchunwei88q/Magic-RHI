#include "CommandListD3D12.h"
#include <CoreMinimal.h>
#include <Common/Checker.h>

namespace RHI
{
    namespace
    {
        D3D12_PRIMITIVE_TOPOLOGY ConvertPrimitiveTopology(RHIPrimitiveTopology topology)
        {
            switch (topology)
            {
            case RHIPrimitiveTopology::PointList: return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
            case RHIPrimitiveTopology::LineList: return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
            case RHIPrimitiveTopology::LineStrip: return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
            case RHIPrimitiveTopology::TriangleList: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            case RHIPrimitiveTopology::TriangleStrip: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
            case RHIPrimitiveTopology::LineListAdj: return D3D_PRIMITIVE_TOPOLOGY_LINELIST_ADJ;
            case RHIPrimitiveTopology::LineStripAdj: return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP_ADJ;
            case RHIPrimitiveTopology::TriangleListAdj: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST_ADJ;
            case RHIPrimitiveTopology::TriangleStripAdj: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP_ADJ;
            default: return D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
            }
        }

        D3D12_PRIMITIVE_TOPOLOGY ConvertControlPointPatchList(uint32_t controlPointCount)
        {
            switch (controlPointCount)
            {
            case 1: return D3D_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST;
            case 2: return D3D_PRIMITIVE_TOPOLOGY_2_CONTROL_POINT_PATCHLIST;
            case 3: return D3D_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST;
            case 4: return D3D_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST;
            case 5: return D3D_PRIMITIVE_TOPOLOGY_5_CONTROL_POINT_PATCHLIST;
            case 6: return D3D_PRIMITIVE_TOPOLOGY_6_CONTROL_POINT_PATCHLIST;
            case 7: return D3D_PRIMITIVE_TOPOLOGY_7_CONTROL_POINT_PATCHLIST;
            case 8: return D3D_PRIMITIVE_TOPOLOGY_8_CONTROL_POINT_PATCHLIST;
            case 9: return D3D_PRIMITIVE_TOPOLOGY_9_CONTROL_POINT_PATCHLIST;
            case 10: return D3D_PRIMITIVE_TOPOLOGY_10_CONTROL_POINT_PATCHLIST;
            case 11: return D3D_PRIMITIVE_TOPOLOGY_11_CONTROL_POINT_PATCHLIST;
            case 12: return D3D_PRIMITIVE_TOPOLOGY_12_CONTROL_POINT_PATCHLIST;
            case 13: return D3D_PRIMITIVE_TOPOLOGY_13_CONTROL_POINT_PATCHLIST;
            case 14: return D3D_PRIMITIVE_TOPOLOGY_14_CONTROL_POINT_PATCHLIST;
            case 15: return D3D_PRIMITIVE_TOPOLOGY_15_CONTROL_POINT_PATCHLIST;
            case 16: return D3D_PRIMITIVE_TOPOLOGY_16_CONTROL_POINT_PATCHLIST;
            case 17: return D3D_PRIMITIVE_TOPOLOGY_17_CONTROL_POINT_PATCHLIST;
            case 18: return D3D_PRIMITIVE_TOPOLOGY_18_CONTROL_POINT_PATCHLIST;
            case 19: return D3D_PRIMITIVE_TOPOLOGY_19_CONTROL_POINT_PATCHLIST;
            case 20: return D3D_PRIMITIVE_TOPOLOGY_20_CONTROL_POINT_PATCHLIST;
            case 21: return D3D_PRIMITIVE_TOPOLOGY_21_CONTROL_POINT_PATCHLIST;
            case 22: return D3D_PRIMITIVE_TOPOLOGY_22_CONTROL_POINT_PATCHLIST;
            case 23: return D3D_PRIMITIVE_TOPOLOGY_23_CONTROL_POINT_PATCHLIST;
            case 24: return D3D_PRIMITIVE_TOPOLOGY_24_CONTROL_POINT_PATCHLIST;
            case 25: return D3D_PRIMITIVE_TOPOLOGY_25_CONTROL_POINT_PATCHLIST;
            case 26: return D3D_PRIMITIVE_TOPOLOGY_26_CONTROL_POINT_PATCHLIST;
            case 27: return D3D_PRIMITIVE_TOPOLOGY_27_CONTROL_POINT_PATCHLIST;
            case 28: return D3D_PRIMITIVE_TOPOLOGY_28_CONTROL_POINT_PATCHLIST;
            case 29: return D3D_PRIMITIVE_TOPOLOGY_29_CONTROL_POINT_PATCHLIST;
            case 30: return D3D_PRIMITIVE_TOPOLOGY_30_CONTROL_POINT_PATCHLIST;
            case 31: return D3D_PRIMITIVE_TOPOLOGY_31_CONTROL_POINT_PATCHLIST;
            case 32: return D3D_PRIMITIVE_TOPOLOGY_32_CONTROL_POINT_PATCHLIST;
            default: return D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
            }
        }

        DXGI_FORMAT ConvertIndexFormat(RHIIndexFormat format)
        {
            switch (format)
            {
            case RHIIndexFormat::Uint16: return DXGI_FORMAT_R16_UINT;
            case RHIIndexFormat::Uint32: return DXGI_FORMAT_R32_UINT;
            default: return DXGI_FORMAT_UNKNOWN;
            }
        }
    }

    void CommandListD3D12::IASetPrimitiveTopology(RHIPrimitiveTopology topology, uint32_t controlPointCount)
    {
        if (topology == RHIPrimitiveTopology::ControlPointPatchList)
        {
            m_pCommandList->IASetPrimitiveTopology(ConvertControlPointPatchList(controlPointCount));
        }
        else
        {
            m_pCommandList->IASetPrimitiveTopology(ConvertPrimitiveTopology(topology));
        }
    }

    void CommandListD3D12::IASetVertexBuffers(uint32_t startSlot, uint32_t numBuffers, RHIBuffer* const* ppBuffers, const uint64_t* pOffsets)
    {
        std::vector<D3D12_VERTEX_BUFFER_VIEW> vertexBufferViews;
        vertexBufferViews.reserve(numBuffers);

        if (startSlot >= MAX_VERTEX_BUFFER_SLOTS || numBuffers > MAX_VERTEX_BUFFER_SLOTS - startSlot)
        {
            Core::WarningCapture::Capture("CommandListD3D12: IASetVertexBuffers exceeds the supported vertex buffer slot count, ignored");
            return;
        }

        for (uint32_t i = 0; i < numBuffers; ++i)
        {
            RHIBuffer* pBuffer = ppBuffers[i];
            ThrowIf(pBuffer == nullptr, "Vertex buffer is null");
            ThrowIf(pBuffer->GetMemoryType() == RHIMemoryHeapType::Readback,
                "Vertex buffers cannot use the readback heap");

            ID3D12Resource* pResource = GetD3D12BufferResource(pBuffer);
            ThrowIf(pResource == nullptr, "Vertex buffer is not a D3D12 buffer");

            // Get the GPU virtual address of the buffer resource
            D3D12_GPU_VIRTUAL_ADDRESS baseAddress = pResource->GetGPUVirtualAddress();
            UINT64 totalSize = pBuffer->GetSize();
            UINT64 offset = (pOffsets != nullptr) ? pOffsets[i] : 0;

            D3D12_VERTEX_BUFFER_VIEW view = {};
            // Set the buffer location, stride, and size for the vertex buffer view
            view.BufferLocation = baseAddress + offset; // If an offset is specified, start reading from the offset
            view.StrideInBytes = pBuffer->GetStride();
            view.SizeInBytes = (UINT)(totalSize - offset);
            vertexBufferViews.push_back(view);
        }

        m_pCommandList->IASetVertexBuffers(startSlot, numBuffers, vertexBufferViews.data());
    }

    void CommandListD3D12::IASetIndexBuffer(RHIBuffer* pIndexBuffer, RHIIndexFormat format, uint64_t offset)
    {
        // nullptr used to mean "unbind" here, which Vulkan has no equivalent for. The RHI therefore
        // has no unbind contract: binding nothing is a caller error on both backends.
        ThrowIf(pIndexBuffer == nullptr, "Index buffer is null");
        ThrowIf(pIndexBuffer->GetMemoryType() == RHIMemoryHeapType::Readback,
            "Index buffers cannot use the readback heap");

        ID3D12Resource* pResource = GetD3D12BufferResource(pIndexBuffer);
        ThrowIf(pResource == nullptr, "Index buffer is not a D3D12 buffer");

        const UINT indexSize = (format == RHIIndexFormat::Uint16) ? 2u : 4u;
        ThrowIf(offset % indexSize != 0,
            "RHIIndexBuffer offset must be a multiple of the index size (" + std::to_string(indexSize) + " bytes)");
        ThrowIf(offset >= pIndexBuffer->GetSize(), "RHIIndexBuffer offset is outside the buffer");

        D3D12_INDEX_BUFFER_VIEW view = {};
        view.BufferLocation = pResource->GetGPUVirtualAddress() + offset;
        view.Format = ConvertIndexFormat(format);
        view.SizeInBytes = (UINT)(pIndexBuffer->GetSize() - offset);
        m_pCommandList->IASetIndexBuffer(&view);
    }
}
