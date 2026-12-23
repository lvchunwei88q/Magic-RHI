#pragma once

#include <d3d12.h>
#include <Common/RHIResourceState.h>

namespace RHI
{
    /**
     * @brief Translate a public resource state into the D3D12 bit mask.
     *
     * Lives in one place because two call sites now need it: the command list's ResourceBarrier,
     * and texture creation (which must hand an initial state to CreateCommittedResource).
     * Keeping two copies would let the "what does a state mean" answer drift apart.
     *
     * Combination states are handled before the switch, since they are not enumerators the
     * switch could match; anything unrecognised falls back to COMMON, which is the only state
     * every resource type accepts.
     */
    inline D3D12_RESOURCE_STATES ConvertToD3D12State(RHIResourceState state)
    {
        if (state == RHIResourceState::Common)
            return D3D12_RESOURCE_STATE_COMMON;
        // D3D12 has no "undefined contents" state; COMMON is the only legal source that carries no
        // promise about what the resource held before, so Undefined collapses into it.
        if (state == RHIResourceState::Undefined)
            return D3D12_RESOURCE_STATE_COMMON;
        if (state == RHIResourceState::Present)
            return D3D12_RESOURCE_STATE_PRESENT;

        switch (state)
        {
            // Basic state
            case RHIResourceState::VertexBuffer:                return D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
            case RHIResourceState::IndexBuffer:                 return D3D12_RESOURCE_STATE_INDEX_BUFFER;
            case RHIResourceState::RenderTarget:                return D3D12_RESOURCE_STATE_RENDER_TARGET;
            case RHIResourceState::UnorderedAccess:             return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            case RHIResourceState::DepthWrite:                  return D3D12_RESOURCE_STATE_DEPTH_WRITE;
            case RHIResourceState::DepthRead:                   return D3D12_RESOURCE_STATE_DEPTH_READ;
            case RHIResourceState::NonPixelShaderResource:      return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            case RHIResourceState::PixelShaderResource:         return D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            case RHIResourceState::StreamOut:                   return D3D12_RESOURCE_STATE_STREAM_OUT;
            case RHIResourceState::IndirectArgument:            return D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
            case RHIResourceState::CopyDest:                    return D3D12_RESOURCE_STATE_COPY_DEST;
            case RHIResourceState::CopySource:                  return D3D12_RESOURCE_STATE_COPY_SOURCE;
            case RHIResourceState::ResolveDest:                 return D3D12_RESOURCE_STATE_RESOLVE_DEST;
            case RHIResourceState::ResolveSource:               return D3D12_RESOURCE_STATE_RESOLVE_SOURCE;
            // Video-related
            case RHIResourceState::VideoDecodeRead:             return D3D12_RESOURCE_STATE_VIDEO_DECODE_READ;
            case RHIResourceState::VideoDecodeWrite:            return D3D12_RESOURCE_STATE_VIDEO_DECODE_WRITE;
            case RHIResourceState::VideoProcessRead:            return D3D12_RESOURCE_STATE_VIDEO_PROCESS_READ;
            case RHIResourceState::VideoProcessWrite:           return D3D12_RESOURCE_STATE_VIDEO_PROCESS_WRITE;
            case RHIResourceState::VideoEncodeRead:             return D3D12_RESOURCE_STATE_VIDEO_ENCODE_READ;
            case RHIResourceState::VideoEncodeWrite:            return D3D12_RESOURCE_STATE_VIDEO_ENCODE_WRITE;
            // Ray tracing
            case RHIResourceState::RaytracingAccelerationStructure: return D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
            // Pixel fill rate
            case RHIResourceState::ShadingRateSource:           return D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE;
            // Combined state
            case RHIResourceState::GenericRead:                 return D3D12_RESOURCE_STATE_GENERIC_READ;
            case RHIResourceState::AllShaderResource:           return D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
            default:
                return D3D12_RESOURCE_STATE_COMMON;
        }
    }
}
