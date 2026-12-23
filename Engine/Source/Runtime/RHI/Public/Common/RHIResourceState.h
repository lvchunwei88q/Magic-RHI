#pragma once
#include <cstdint>
#include <Utilities/EnumClassFlags.h>

namespace RHI
{
/**
 * @brief
 */
enum class RHIResourceState : uint64_t
{
	// Basic state
    Common                      	= 0,
    VertexBuffer                	= 0x1,
    IndexBuffer                		= 0x2,
    RenderTarget                	= 0x4,
    UnorderedAccess             	= 0x8,
    DepthWrite                  	= 0x10,
    DepthRead                   	= 0x20,
    NonPixelShaderResource      	= 0x40,
    PixelShaderResource         	= 0x80,
    StreamOut                   	= 0x100,
    IndirectArgument            	= 0x200,
    CopyDest                    	= 0x400,
    CopySource                  	= 0x800,
    ResolveDest                 	= 0x1000,
    ResolveSource               	= 0x2000,
    // Video-related	
    VideoDecodeRead             	= 0x10000,
    VideoDecodeWrite            	= 0x20000,
    VideoProcessRead            	= 0x40000,
    VideoProcessWrite           	= 0x80000,
    VideoEncodeRead             	= 0x200000,
    VideoEncodeWrite            	= 0x800000,
    // Ray tracing
    RaytracingAccelerationStructure = 0x400000,
    // Pixel fill rate
    ShadingRateSource             	= 0x1000000,
    // Combined state
    Present                     	= 0x2000000,
    // Not a state the GPU can work in: it means "the contents are undefined and may be thrown
    // away", which every backend accepts as the source of a transition. Vulkan maps it to
    // VK_IMAGE_LAYOUT_UNDEFINED (transition needs no cache flush), D3D12 to COMMON.
    Undefined                   	= 0x4000000,
    GenericRead                 	= VertexBuffer | IndexBuffer | NonPixelShaderResource | 
                  						PixelShaderResource | IndirectArgument | CopySource | ResolveSource,
    AllShaderResource           	= NonPixelShaderResource | PixelShaderResource,
};
ENUM_CLASS_FLAGS(RHIResourceState);
}
