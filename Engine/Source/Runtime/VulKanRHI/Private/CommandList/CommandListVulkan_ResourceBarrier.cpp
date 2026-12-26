#include <CoreMinimal.h>
#include "CommandListVulkan.h"
#include "StateConversionVulkan.h"

namespace RHI
{
    void CommandListVulkan::ResourceBarrier(uint32_t numBarriers, const BarrierDesc* pBarriers)
    {
        if (numBarriers == 0 || pBarriers == nullptr || m_CommandBuffer == VK_NULL_HANDLE)
            return;

        // A rendering scope must be closed by the caller before its attachments are transitioned.
        // Ending it here would silently split whatever the caller thought was one scope.
        ThrowIf(m_InProgressRendering,
            "ResourceBarrier cannot be recorded inside a rendering scope; call EndRendering first");

        for (uint32_t i = 0; i < numBarriers; ++i)
        {
            const auto& rhiBarrier = pBarriers[i];

            switch (rhiBarrier.Type)
            {
            case ResourceBarrierType::Transition:
            {
                const auto& trans = rhiBarrier.Transition;
                if (!trans.pResource) continue;

                // src
                VkPipelineStageFlags srcStage = ConvertToVkPipelineStageFlags(trans.StateBefore);
                VkAccessFlags srcAccess = ConvertToVkAccessFlags(trans.StateBefore);
                VkImageLayout oldLayout = ConvertToVkImageLayout(trans.StateBefore);

                // dst
                VkPipelineStageFlags dstStage = ConvertToVkPipelineStageFlags(trans.StateAfter);
                VkAccessFlags dstAccess = ConvertToVkAccessFlags(trans.StateAfter);
                VkImageLayout newLayout = ConvertToVkImageLayout(trans.StateAfter);

                if (rhiBarrier.ResourceType == BarrierResourceType::Texture)
                {
                    TextureVulkan* pTexture = SafeCast<TextureVulkan>(trans.pResource);
                    ThrowIf(pTexture == nullptr, "Barrier resource is not a Vulkan texture");

                    // The image was transitioned into a usable layout when it was created, so the
                    // declared StateBefore is the truth here - there is no first-use special case.
                    VkImageMemoryBarrier imageBarrier{};
                    imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                    imageBarrier.image = pTexture->GetImage();
                    imageBarrier.oldLayout = oldLayout;
                    imageBarrier.newLayout = newLayout;
                    imageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    imageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    imageBarrier.srcAccessMask = srcAccess;
                    imageBarrier.dstAccessMask = dstAccess;

                    const RHITextureFormat format = pTexture->GetDesc().Format;
                    imageBarrier.subresourceRange.aspectMask = GetImageAspectMask(format);

                    if (trans.Subresource == UINT32_MAX) // -1 means all
                    {
                        imageBarrier.subresourceRange.baseMipLevel = 0;
                        imageBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
                        imageBarrier.subresourceRange.baseArrayLayer = 0;
                        imageBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
                    }
                    else
                    {
                        // Quick breakdown: If the subresource is exact, you might need to calculate Mip and Array based on the texture's format.
                        imageBarrier.subresourceRange.baseMipLevel = trans.Subresource;
                        imageBarrier.subresourceRange.levelCount = 1;
                        imageBarrier.subresourceRange.baseArrayLayer = 0;
                        imageBarrier.subresourceRange.layerCount = 1;
                    }

                    vkCmdPipelineBarrier(m_CommandBuffer, srcStage, dstStage, 0,
                        0, nullptr, 0, nullptr, 1, &imageBarrier);
                }
                else if (rhiBarrier.ResourceType == BarrierResourceType::Buffer)
                {
                    ThrowIf(trans.pResource == nullptr || trans.pResource->GetType() != RRT_Buffer,
                        "ResourceBarrier: resource is not a buffer");
                    const VkBuffer buffer = GetVulkanBufferHandle(static_cast<RHIBuffer*>(trans.pResource));
                    ThrowIf(buffer == VK_NULL_HANDLE, "ResourceBarrier: buffer is not a Vulkan buffer");

                    VkBufferMemoryBarrier bufferBarrier{};
                    bufferBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
                    bufferBarrier.buffer = buffer;
                    bufferBarrier.srcAccessMask = srcAccess;
                    bufferBarrier.dstAccessMask = dstAccess;
                    bufferBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    bufferBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    bufferBarrier.offset = 0;
                    bufferBarrier.size = VK_WHOLE_SIZE;

                    vkCmdPipelineBarrier(m_CommandBuffer, srcStage, dstStage, 0,
                        0, nullptr, 1, &bufferBarrier, 0, nullptr);
                }
                break;
            }
            case ResourceBarrierType::UAV:
            {
                // D3D12 的 UAV 屏障在 Vulkan 中等同于全局 Memory Barrier
                VkMemoryBarrier memBarrier{};
                memBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
                memBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
                memBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

                vkCmdPipelineBarrier(m_CommandBuffer,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                    0, 1, &memBarrier, 0, nullptr, 0, nullptr);
                break;
            }
            case ResourceBarrierType::Aliasing:
            {
                // Vulkan 没有直接的 Aliasing 屏障，通常用全局内存屏障实现
                VkMemoryBarrier memBarrier{};
                memBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
                memBarrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
                memBarrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;

                vkCmdPipelineBarrier(m_CommandBuffer,
                    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                    0, 1, &memBarrier, 0, nullptr, 0, nullptr);
                break;
            }
            default:
                Core::ErrorCapture::Capture("Unknown barrier type");
                break;
            }
        }
    }
}
