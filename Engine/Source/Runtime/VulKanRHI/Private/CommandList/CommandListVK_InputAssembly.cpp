#include "RHICommandListVulKan.h"
#include <Common/Checker.h>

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
    }

    void CommandListVulKan::IASetPrimitiveTopology(RHIPrimitiveTopology topology, uint32_t controlPointCount)
    {
        if (topology == RHIPrimitiveTopology::ControlPointPatchList)
        {
            // PATCH_LIST also needs VkPipelineTessellationStateCreateInfo::patchControlPoints,
            // which is static (or dynamic via extended_dynamic_state2). Not wired up yet.
            Core::WarningCapture::Capture("CommandListVulKan: ControlPointPatchList is not supported yet, topology ignored");
            return;
        }

        if (m_pfnCmdSetPrimitiveTopologyEXT == nullptr)
        {
            // Without VK_EXT_extended_dynamic_state the topology is baked into the pipeline object,
            // so it cannot change between draws on the same PSO.
            Core::WarningCapture::Capture("CommandListVulKan: VK_EXT_extended_dynamic_state unavailable, IASetPrimitiveTopology ignored");
            return;
        }

        m_pfnCmdSetPrimitiveTopologyEXT(m_CommandBuffer, ToVkPrimitiveTopology(topology));
        // m_CurrentTopology = topology;
    }

    void CommandListVulKan::IASetVertexBuffers(uint32_t startSlot, uint32_t numBuffers, RHIVertexBuffer* const* ppBuffers, const uint64_t* pOffsets)
    {
    }

    void CommandListVulKan::IASetIndexBuffer(RHIIndexBuffer* pIndexBuffer, RHIIndexFormat format, uint64_t offset)
    {
    }
}
