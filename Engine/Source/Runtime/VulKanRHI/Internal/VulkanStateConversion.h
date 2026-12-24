#pragma once

#include <vulkan/vulkan.h>
#include <Common/RHIResourceState.h>
#include <Common/RHITextureFormat.h>
#include <RHIDescriptorView.h>

namespace RHI
{
    /**
     * @brief Translate a public resource state into a Vulkan image layout.
     *
     * Lives in one place because three call sites need the same answer now: the command list's
     * ResourceBarrier, texture creation, and swap chain creation (both of the latter have to put
     * a fresh image into the state the caller declared). Keeping copies would let the "what does
     * a state mean" answer drift apart between recording a barrier and initializing an image.
     */
    inline VkImageLayout ConvertToVkImageLayout(RHIResourceState stateAfter)
    {
        // Checked first: UNDEFINED is a legal source only, and it has to stay UNDEFINED so the
        // driver knows the old contents can be discarded (no cache flush, no read-after-write).
        if (stateAfter == RHIResourceState::Undefined)
            return VK_IMAGE_LAYOUT_UNDEFINED;

        if ((stateAfter & RHIResourceState::Present) != RHIResourceState::Common)
            return VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        if ((stateAfter & RHIResourceState::RenderTarget) != RHIResourceState::Common)
            return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        if ((stateAfter & RHIResourceState::DepthWrite) != RHIResourceState::Common)
            return VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        if ((stateAfter & RHIResourceState::DepthRead) != RHIResourceState::Common)
            return VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        if ((stateAfter & (RHIResourceState::CopyDest | RHIResourceState::ResolveDest)) != RHIResourceState::Common)
            return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

        if ((stateAfter & (RHIResourceState::CopySource | RHIResourceState::ResolveSource)) != RHIResourceState::Common)
            return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        if ((stateAfter & RHIResourceState::AllShaderResource) != RHIResourceState::Common)
            return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        return VK_IMAGE_LAYOUT_GENERAL; // backstop
    }

    // Bitwise Analysis: Converting RHI States to Vulkan Access Flags
    inline VkAccessFlags ConvertToVkAccessFlags(RHIResourceState state)
    {
        // Nothing was written or read before the transition, so there is nothing to flush.
        if (state == RHIResourceState::Undefined)
            return 0;

        VkAccessFlags flags = 0;

        if ((state & RHIResourceState::VertexBuffer) != RHIResourceState::Common)       flags |= VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
        if ((state & RHIResourceState::IndexBuffer) != RHIResourceState::Common)        flags |= VK_ACCESS_INDEX_READ_BIT;
        if ((state & RHIResourceState::RenderTarget) != RHIResourceState::Common)       flags |= VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        if ((state & RHIResourceState::UnorderedAccess) != RHIResourceState::Common)    flags |= VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

        if ((state & RHIResourceState::DepthWrite) != RHIResourceState::Common)         flags |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        else if ((state & RHIResourceState::DepthRead) != RHIResourceState::Common)     flags |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;

        if ((state & RHIResourceState::AllShaderResource) != RHIResourceState::Common)   flags |= VK_ACCESS_SHADER_READ_BIT;

        if ((state & RHIResourceState::IndirectArgument) != RHIResourceState::Common)   flags |= VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
        if ((state & (RHIResourceState::CopyDest | RHIResourceState::ResolveDest)) != RHIResourceState::Common)     flags |= VK_ACCESS_TRANSFER_WRITE_BIT;
        if ((state & (RHIResourceState::CopySource | RHIResourceState::ResolveSource)) != RHIResourceState::Common) flags |= VK_ACCESS_TRANSFER_READ_BIT;

        // The Present state usually means the memory is being read (read by the rendering engine)
        if ((state & RHIResourceState::Present) != RHIResourceState::Common)            flags |= VK_ACCESS_MEMORY_READ_BIT;

        return (flags == 0) ? (VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT) : flags;
    }

    // Bitwise Analysis: Converting RHI States to Vulkan Pipeline Stages
    inline VkPipelineStageFlags ConvertToVkPipelineStageFlags(RHIResourceState state)
    {
        // Nothing has run against the image yet, so the transition starts at the top of the pipe
        // instead of falling through to the ALL_COMMANDS backstop below.
        if (state == RHIResourceState::Undefined)
            return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;

        VkPipelineStageFlags flags = 0;

        if ((state & (RHIResourceState::VertexBuffer | RHIResourceState::IndexBuffer)) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_VERTEX_INPUT_BIT;

        if ((state & RHIResourceState::RenderTarget) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

        if ((state & (RHIResourceState::DepthWrite | RHIResourceState::DepthRead)) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;

        if ((state & RHIResourceState::PixelShaderResource) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        if ((state & RHIResourceState::NonPixelShaderResource) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        if ((state & RHIResourceState::UnorderedAccess) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

        if ((state & (RHIResourceState::CopyDest | RHIResourceState::CopySource | RHIResourceState::ResolveDest | RHIResourceState::ResolveSource)) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_TRANSFER_BIT;

        if ((state & RHIResourceState::IndirectArgument) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;

        // Present usually happens at the end of all commands
        if ((state & RHIResourceState::Present) != RHIResourceState::Common)
            flags |= VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;

        return (flags == 0) ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : flags;
    }

    /**
     * @brief Which aspect of an image a barrier or a view has to cover.
     *
     * Derived from the format, never from the states involved: a depth-only format such as
     * D32_FLOAT has no stencil aspect, and asking for STENCIL_BIT on it is a validation error.
     */
    inline VkImageAspectFlags GetImageAspectMask(RHITextureFormat format)
    {
        if (!IsDepthFormat(format))
            return VK_IMAGE_ASPECT_COLOR_BIT;

        return IsStencilFormat(format)
            ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
            : VK_IMAGE_ASPECT_DEPTH_BIT;
    }

    /**
     * @brief Convert the view aspect selected by the caller.
     *
     * ResolveTextureViewDesc has already checked that the aspect matches the texture format.
     */
    inline VkImageAspectFlags ToVkImageAspectMask(RHIImageAspect aspect)
    {
        switch (aspect)
        {
        case RHIImageAspect::Color:        return VK_IMAGE_ASPECT_COLOR_BIT;
        case RHIImageAspect::Depth:        return VK_IMAGE_ASPECT_DEPTH_BIT;
        case RHIImageAspect::Stencil:      return VK_IMAGE_ASPECT_STENCIL_BIT;
        case RHIImageAspect::DepthStencil: return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        default:                           return VK_IMAGE_ASPECT_COLOR_BIT;
        }
    }

    /**
     * @brief Map the public texture view shape to a Vulkan image view type.
     */
    inline VkImageViewType ToVkImageViewType(TextureViewType type)
    {
        switch (type)
        {
        case TextureViewType::Texture2D:
        case TextureViewType::Texture2DMS:
            return VK_IMAGE_VIEW_TYPE_2D;
        case TextureViewType::Texture2DArray:
        case TextureViewType::Texture2DMSArray:
            return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        case TextureViewType::Texture3D:
            return VK_IMAGE_VIEW_TYPE_3D;
        default:
            return VK_IMAGE_VIEW_TYPE_2D;
        }
    }

    /**
     * @brief Record "this image has no usable content yet, put it into TargetState" into a buffer.
     *
     * oldLayout is UNDEFINED on purpose: it is the only layout from which any transition is legal,
     * and it means the previous content may be discarded. This is what lets an image be created
     * already usable instead of leaving the first real barrier to guess.
     */
    inline void RecordInitializeImageLayout(VkCommandBuffer commandBuffer, VkImage image,
                                            VkImageAspectFlags aspectMask, RHIResourceState targetState)
    {
        if (commandBuffer == VK_NULL_HANDLE || image == VK_NULL_HANDLE)
            return;

        VkImageMemoryBarrier barrier{};
        barrier.sType                       = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout                   = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout                   = ConvertToVkImageLayout(targetState);
        barrier.srcQueueFamilyIndex         = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex         = VK_QUEUE_FAMILY_IGNORED;
        barrier.image                       = image;
        barrier.srcAccessMask               = 0;
        barrier.dstAccessMask               = ConvertToVkAccessFlags(targetState);
        barrier.subresourceRange.aspectMask = aspectMask;
        barrier.subresourceRange.baseMipLevel   = 0;
        barrier.subresourceRange.levelCount     = VK_REMAINING_MIP_LEVELS;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount     = VK_REMAINING_ARRAY_LAYERS;

        vkCmdPipelineBarrier(commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            ConvertToVkPipelineStageFlags(targetState),
            0, 0, nullptr, 0, nullptr, 1, &barrier);
    }
}
