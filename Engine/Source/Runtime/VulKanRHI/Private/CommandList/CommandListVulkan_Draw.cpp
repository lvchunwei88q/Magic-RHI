#include "RHICommandListVulkan.h"

namespace RHI
{
    void CommandListVulkan::Draw(uint32_t vertexCount, uint32_t startVertexLocation)
    {
        vkCmdDraw(m_CommandBuffer, vertexCount, 1, startVertexLocation, 0);
    }

    void CommandListVulkan::DrawIndexed(uint32_t indexCount, uint32_t startIndexLocation, int32_t baseVertexLocation)
    {
        vkCmdDrawIndexed(m_CommandBuffer, indexCount, 1, startIndexLocation, baseVertexLocation, 0);
    }

    void CommandListVulkan::DrawInstanced(uint32_t vertexCountPerInstance, uint32_t instanceCount, uint32_t startVertexLocation, uint32_t startInstanceLocation)
    {
        vkCmdDraw(m_CommandBuffer, vertexCountPerInstance, instanceCount, startVertexLocation, startInstanceLocation);
    }

    void CommandListVulkan::DrawIndexedInstanced(uint32_t indexCountPerInstance, uint32_t instanceCount, uint32_t startIndexLocation, int32_t baseVertexLocation, uint32_t startInstanceLocation)
    {
        vkCmdDrawIndexed(m_CommandBuffer, indexCountPerInstance, instanceCount, startIndexLocation, baseVertexLocation, startInstanceLocation);
    }

    void CommandListVulkan::Dispatch(uint32_t threadGroupCountX, uint32_t threadGroupCountY, uint32_t threadGroupCountZ)
    {
        vkCmdDispatch(m_CommandBuffer, threadGroupCountX, threadGroupCountY, threadGroupCountZ);
    }
}
