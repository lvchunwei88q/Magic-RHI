#include "CommandListVulkan.h"
#include <Common/Checker.h>
#include <string>

namespace RHI
{
    namespace
    {
        /**
        * @brief RHI topology -> Vulkan topology.
        */
        VkPrimitiveTopology ToVkPrimitiveTopology(RHIPrimitiveTopology topology)
        {
            switch (topology)
            {
            case RHIPrimitiveTopology::PointList:        return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
            case RHIPrimitiveTopology::LineList:         return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            case RHIPrimitiveTopology::LineStrip:        return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
            case RHIPrimitiveTopology::TriangleList:     return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            case RHIPrimitiveTopology::TriangleStrip:    return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            case RHIPrimitiveTopology::LineListAdj:      return VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY;
            case RHIPrimitiveTopology::LineStripAdj:     return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY;
            case RHIPrimitiveTopology::TriangleListAdj:  return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY;
            case RHIPrimitiveTopology::TriangleStripAdj: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP_WITH_ADJACENCY;
            case RHIPrimitiveTopology::ControlPointPatchList: return VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
            default:                                     return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            }
        }
            
        /**
        * @brief Translate a public index format into a Vulkan index type.
        *
        * Only two formats exist, and the type also fixes the alignment vkCmdBindIndexBuffer demands
        * on the offset, so the size comes from the same answer instead of a second switch.
        */
        inline VkIndexType ConvertToVkIndexType(RHIIndexFormat format)
        {
            switch (format)
            {
            case RHIIndexFormat::Uint16: return VK_INDEX_TYPE_UINT16;
            case RHIIndexFormat::Uint32: return VK_INDEX_TYPE_UINT32;
            default:                     return VK_INDEX_TYPE_MAX_ENUM;
            }
        }
    }

    void CommandListVulkan::IASetPrimitiveTopology(RHIPrimitiveTopology topology, uint32_t controlPointCount)
    {
        if (topology == RHIPrimitiveTopology::ControlPointPatchList)
        {
            // PATCH_LIST also needs VkPipelineTessellationStateCreateInfo::patchControlPoints,
            // which is static (or dynamic via extended_dynamic_state2). Not wired up yet.
            Core::WarningCapture::Capture("CommandListVulkan: ControlPointPatchList is not supported yet, topology ignored");
            return;
        }

        if (m_pfnCmdSetPrimitiveTopologyEXT == nullptr)
        {
            // Without VK_EXT_extended_dynamic_state the topology is baked into the pipeline object,
            // so it cannot change between draws on the same PSO.
            Core::WarningCapture::Capture("CommandListVulkan: VK_EXT_extended_dynamic_state unavailable, IASetPrimitiveTopology ignored");
            return;
        }

        m_pfnCmdSetPrimitiveTopologyEXT(m_CommandBuffer, ToVkPrimitiveTopology(topology));
        // m_CurrentTopology = topology;
    }

    void CommandListVulkan::IASetVertexBuffers(uint32_t startSlot, uint32_t numBuffers, RHIBuffer* const* ppBuffers, const uint64_t* pOffsets)
    {
        if (m_CommandBuffer == VK_NULL_HANDLE || ppBuffers == nullptr || numBuffers == 0)
            return;

        // The RHI slot index maps 1:1 onto the Vulkan vertex binding index, so the array is
        // filled by slot position and never compacted (a hole stays VK_NULL_HANDLE = unbound).
        if (startSlot >= MAX_VERTEX_BUFFER_SLOTS || numBuffers > MAX_VERTEX_BUFFER_SLOTS - startSlot)
        {
            Core::WarningCapture::Capture("CommandListVulkan: IASetVertexBuffers exceeds the supported vertex buffer slot count, ignored");
            return;
        }

        VkBuffer vkBuffers[MAX_VERTEX_BUFFER_SLOTS] = {};
        VkDeviceSize vkOffsets[MAX_VERTEX_BUFFER_SLOTS] = {};
        uint32_t bindingCount = 0;
        uint32_t nullSlots = 0;

        for (uint32_t i = 0; i < numBuffers; ++i)
        {
            vkOffsets[i] = pOffsets != nullptr ? pOffsets[i] : 0;

            if (ppBuffers[i] != nullptr)
            {
                ThrowIf(ppBuffers[i]->GetMemoryType() == RHIMemoryHeapType::Readback,
                    "Vertex buffers cannot use the readback heap");
                vkBuffers[i] = GetVulkanBufferHandle(ppBuffers[i]);
                ThrowIf(vkBuffers[i] == VK_NULL_HANDLE, "Vertex buffer is not a Vulkan buffer");
            }

            if (vkBuffers[i] == VK_NULL_HANDLE)
            {
                ++nullSlots; continue;
            }

            // Only bind up to the last slot that really holds a buffer.
            bindingCount = i + 1;
        }

        if (nullSlots > 0)
        {
            Core::WarningCapture::Capture("CommandListVulkan: IASetVertexBuffers received a null vertex buffer, that slot is left unbound");
        }

        if (bindingCount == 0)
        {
            Core::WarningCapture::Capture("CommandListVulkan: IASetVertexBuffers has no valid vertex buffer to bind, ignored");
            return;
        }

        // NOTE: vkOffsets is required to be 8-byte aligned; a non-zero RHI offset is added on top of
        // the buffer start, matching the D3D12 VertexBufferView semantics.
        vkCmdBindVertexBuffers(m_CommandBuffer, startSlot, bindingCount, vkBuffers, vkOffsets);
    }

    void CommandListVulkan::IASetIndexBuffer(RHIBuffer* pIndexBuffer, RHIIndexFormat format, uint64_t offset)
    {
        // There is no unbind in Vulkan, so a null buffer is a caller error instead of a reset.
        ThrowIf(m_CommandBuffer == VK_NULL_HANDLE, "Unable to bind an index buffer without an active command buffer");
        ThrowIf(pIndexBuffer == nullptr, "Index buffer is null");
        ThrowIf(pIndexBuffer->GetMemoryType() == RHIMemoryHeapType::Readback,
            "Index buffers cannot use the readback heap");

        const VkIndexType indexType = ConvertToVkIndexType(format);
        ThrowIf(indexType == VK_INDEX_TYPE_MAX_ENUM, "RHIIndexBuffer format is not a valid index format");

        // Vulkan requires the offset to be a multiple of the index size; D3D12 is happy with any
        // 4-byte aligned location, so the stricter rule is the one the RHI exposes.
        const uint64_t indexSize = (indexType == VK_INDEX_TYPE_UINT16) ? 2ull : 4ull;
        ThrowIf(offset % indexSize != 0,
            "RHIIndexBuffer offset must be a multiple of the index size (" + std::to_string(indexSize) + " bytes)");

        const VkBuffer vkBuffer = GetVulkanBufferHandle(pIndexBuffer);
        ThrowIf(vkBuffer == VK_NULL_HANDLE, "Index buffer is not a Vulkan buffer");
        ThrowIf(offset >= pIndexBuffer->GetSize(), "RHIIndexBuffer offset is outside the buffer");

        vkCmdBindIndexBuffer(m_CommandBuffer, vkBuffer, offset, indexType);
    }
}
