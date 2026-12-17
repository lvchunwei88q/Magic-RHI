#pragma once
#include <cstdint>
#include <Utilities/EnumClassFlags.h>

#define MAX_uint32_t 0xFFFFFFFF
#define MAX_uint8_t 0xFF

namespace RHI
{
/**
* @brief RHI Type Enum.
*/
enum class RHIType : uint8_t
{
	None = 0,
	D3D12   = 1 <<  1,      // DirectX 12
	VulKan  = 1 <<  2,      // Vulkan
	// More RHI types ...

	Unknown = 0xFF,      // Unknown
};
ENUM_CLASS_FLAGS(RHIType);

/**
 * @brief Core Device Initialization State - Place user-uninitialized device.
 */
enum class InitialState : uint8_t {
	Initialize = 1,
	Shutdown = 2,
};

/**
 * @brief How deep the caller wants the swap chain to be, expressed as intent rather than a number.
 *
 * This is an expectation, not a contract: a backend that cannot benefit from a deeper chain is
 * free to ignore it. D3D12 does exactly that and keeps RHI_MULTI_BUFFERING buffers, because DXGI
 * has no acquire step and the extra image only adds latency. The real count is always the one
 * reported by ISwapChain::GetBackBufferCount(); size every per-image resource from that, never
 * from this enum.
 */
enum class RHISwapChainDepth : uint32_t
{
    /**
     * Backend standard: D3D12 creates RHI_MULTI_BUFFERING buffers, Vulkan requests
     * minImageCount + 1. This is the right choice unless a measurement says otherwise.
     */
    Default = 0,

    /**
     * One buffer more than Default. It exists for scenes where the CPU and GPU frame times are
     * close (roughly within 20%) and the CPU keeps running ahead of the GPU.
     *
     * @note Implemented by Vulkan only. The CPU stops stalling inside vkAcquireNextImageKHR while
     *       the presentation engine still owns every image - measured about +10% throughput on a
     *       balanced full-screen fluid scene. D3D12 ignores this value on purpose: it has no
     *       acquire step (the wait lives inside Present), a fourth buffer measured as no gain, and
     *       the only real effect would be one more frame of latency. Never assume the extra buffer
     *       exists; GetBackBufferCount() is the only answer.
     * @note What it costs: one extra back buffer of memory, and one extra frame of latency when
     *       VSync is on (with VSync off the extra image stays idle and latency is unchanged).
     * @note When it does nothing: if the GPU is clearly the bottleneck (GPU frame time two times
     *       the CPU's or more) the present call already throttles the CPU and the queue never
     *       fills up; if the CPU is clearly the bottleneck the image is consumed too slowly to
     *       ever run out. Only the balanced case benefits.
     */
    ExtraBuffer = 1,
};

/**
 * @brief An enumeration of the different RHI reference types.
 */
enum RHIResourceType : uint8_t
{
	RRT_None,

	RRT_SamplerState,
	RRT_RasterizerState,
	RRT_DepthStencilState,
	RRT_BlendState,
	RRT_VertexDeclaration,
	RRT_VertexShader,
	RRT_MeshShader,
	RRT_AmplificationShader,
	RRT_PixelShader,
	RRT_GeometryShader,
	RRT_RayTracingShader,
	RRT_ComputeShader,
	RRT_GraphicsPipelineState,
	RRT_ComputePipelineState,
	RRT_RayTracingPipelineState,
	RRT_BoundShaderState,
	RRT_UniformBufferLayout,
	RRT_UniformBuffer,
	RRT_Buffer,
	RRT_Texture,
	RRT_TextureReference,
	RRT_TimestampCalibrationQuery,
	RRT_GPUFence,
	RRT_RenderQuery,
	RRT_RenderQueryPool,
	RRT_Viewport,
	RRT_ConstantBufferView,
	RRT_UnorderedAccessView,
	RRT_ShaderResourceView,
	RRT_DepthStencilView,
	RRT_RenderTargetView,
	RRT_RayTracingAccelerationStructure,
	RRT_RayTracingShaderBindingTable,
	RRT_StagingBuffer,
	RRT_CustomPresent,
	RRT_ShaderLibrary,
	RRT_ShaderBundle,
	RRT_WorkGraphShader,
	RRT_WorkGraphPipelineState,
	RRT_StreamSourceSlot,
	RRT_ResourceCollection,

	RRT_Num
};

/**
 * @brief
 */
enum class RHIDescriptorHeapType : uint8_t
{
	Standard,
	Sampler,
	Count,
	Invalid = MAX_uint8_t
};

/**
 * @brief Descriptor quota type
 */
enum class RHIDescriptorQuotaType : uint8_t
{
	Sampler = 0,              // Sampler state: how a texture is filtered and addressed (not the texture itself)
	CombinedImageSampler,     // Texture and sampler bound together in one binding
	SampledImage,             // Texture sampled read-only by a shader (texture SRV)
	StorageImage,             // Texture readable and writable by a shader (texture UAV)
	UniformTexelBuffer,       // Read-only formatted buffer read with a pixel format (a buffer SRV variant)
	StorageTexelBuffer,       // Read-write formatted buffer (a buffer UAV variant)
	UniformBuffer,            // Constant buffer: small read-only data read by shaders, e.g. the MVP matrix (CBV)
	StorageBuffer,            // Storage buffer: large read-write structured data (buffer SRV/UAV)
	Count
};

/**
 * @brief
 */
enum class SamplerFilter : uint8_t
{
	Point,
	Bilinear,
	Trilinear,
	Anisotropic
};

/**
 * @brief
 */
enum class SamplerAddressMode : uint8_t
{
	Wrap,
	Mirror,
	Clamp,
	Border,
	MirrorOnce
};

/**
 * @brief Comparison function, shared by depth, stencil and comparison samplers.
 * The eight values line up one-to-one with D3D12_COMPARISON_FUNC and VkCompareOp.
 */
enum class RHICompareFunc : uint8_t
{
	Never,
	Less,
	Equal,
	LessEqual,
	Greater,
	NotEqual,
	GreaterEqual,
	Always
};

/**
 * @brief Polygon fill mode（D3D12_FILL_MODE / VkPolygonMode）。
 */
enum class RHIFillMode : uint8_t
{
	Wireframe,
	Solid
};

/**
 * @brief Triangle culling mode（D3D12_CULL_MODE / VkCullModeFlags）。
 */
enum class RHICullMode : uint8_t
{
	None,
	Front,
	Back
};

/**
 * @brief Blend factor（D3D12_BLEND / VkBlendFactor）。
 */
enum class RHIBlendFactor : uint8_t
{
	Zero,
	One,
	SrcColor,
	InvSrcColor,
	SrcAlpha,
	InvSrcAlpha,
	DestAlpha,
	InvDestAlpha,
	DestColor,
	InvDestColor,
	SrcAlphaSaturate,
	BlendFactor,
	InvBlendFactor,
	Src1Color,
	InvSrc1Color,
	Src1Alpha,
	InvSrc1Alpha
};

/**
 * @brief Blend operation（D3D12_BLEND_OP / VkBlendOp）。
 */
enum class RHIBlendOp : uint8_t
{
	Add,
	Subtract,
	ReverseSubtract,
	Min,
	Max
};

/**
 * @brief Color write mask bits（D3D12_COLOR_WRITE_ENABLE / VkColorComponentFlagBits）。
 */
enum class RHIColorWriteMask : uint8_t
{
	None  = 0,
	Red   = 1 << 0,
	Green = 1 << 1,
	Blue  = 1 << 2,
	Alpha = 1 << 3,
	All   = Red | Green | Blue | Alpha
};
ENUM_CLASS_FLAGS(RHIColorWriteMask);

/**
 * @brief Stencil operation（D3D12_STENCIL_OP / VkStencilOp）。
 */
enum class RHIStencilOp : uint8_t
{
	Keep,
	Zero,
	Replace,
	IncrementSaturate,
	DecrementSaturate,
	Invert,
	Increment,
	Decrement
};

/**
 * @brief Buffer heap type, which determines the buffer's memory location and CPU/GPU access permissions.
 */
enum class BufferHeapType : uint8_t
{
	/**
	 * @brief Default 堆（GPU 本地显存）。
	 * CPU 访问：不可访问；GPU 访问：读写。
	 */
	Default,
	
	/**
	 * @brief Upload 堆（CPU 上传）。
	 * CPU 访问：可写入；GPU 访问：可读取。
	 */
	Upload,
	
	/**
	 * @brief Readback 堆（CPU 回读）。
	 * CPU 访问：可读写；GPU 访问：只写（或作为拷贝目标）。
	 */
	Readback
};

/**
 * @brief Command Type.
 */
enum class RHICmdType : uint8_t
{
	Graphics,
	Compute,
	Copy
};

/**
 * @brief RHI Texture Format.
 */
enum class RHITextureFormat : uint8_t
{
	Unknown = 0,
	// 8-bit per component
	R8_UNORM,
	R8_SNORM,
	R8_UINT,
	R8_SINT,
	R8_SRGB,
	// 16-bit per component
	R16_UNORM,
	R16_SNORM,
	R16_UINT,
	R16_SINT,
	R16_FLOAT,
	// 8-bit 2 components
	R8G8_UNORM,
	R8G8_SNORM,
	R8G8_UINT,
	R8G8_SINT,
	R8G8_SRGB,
	// 16-bit 2 components
	R16G16_UNORM,
	R16G16_SNORM,
	R16G16_UINT,
	R16G16_SINT,
	R16G16_FLOAT,
	// 32-bit 2 components
	R32G32_UINT,
	R32G32_SINT,
	R32G32_FLOAT,
	// 8-bit 4 components
	R8G8B8A8_UNORM,
	R8G8B8A8_SNORM,
	R8G8B8A8_UINT,
	R8G8B8A8_SINT,
	R8G8B8A8_SRGB,
	// 16-bit 4 components
	R16G16B16A16_UNORM,
	R16G16B16A16_SNORM,
	R16G16B16A16_UINT,
	R16G16B16A16_SINT,
	R16G16B16A16_FLOAT,
	// 32-bit 3 components
    R32G32B32_UINT,
    R32G32B32_SINT,
    R32G32B32_FLOAT, 
	// 32-bit 4 components
	R32G32B32A32_UINT,
	R32G32B32A32_SINT,
	R32G32B32A32_FLOAT,
	// 10:10:10:2 packed
	R10G10B10A2_UNORM,
	R10G10B10A2_UINT,
	// 11:11:10 packed
	R11G11B10_FLOAT,
	// 5:6:5 packed
	B5G6R5_UNORM,
	// 5:5:5:1 packed
	B5G5R5A1_UNORM,
	// 4:4:4:4 packed
	B4G4R4A4_UNORM,
	// BGRA formats
	B8G8R8A8_UNORM,
	B8G8R8A8_SRGB,
	B8G8R8X8_UNORM,
	B8G8R8X8_SRGB,
	// Depth formats
	D16_UNORM,
	D24_UNORM_S8_UINT,
	D32_FLOAT,
	D32_FLOAT_S8X24_UINT,
	// Compressed formats (BC)
	BC1_UNORM,
	BC1_UNORM_SRGB,
	BC2_UNORM,
	BC2_UNORM_SRGB,
	BC3_UNORM,
	BC3_UNORM_SRGB,
	BC4_UNORM,
	BC4_SNORM,
	BC5_UNORM,
	BC5_SNORM,
	BC6H_UF16,
	BC6H_SF16,
	BC7_UNORM,
	BC7_UNORM_SRGB,
	// Typeless (for creating views with different formats)
	R8G8B8A8_TYPELESS,
	R16G16B16A16_TYPELESS,
	R32G32B32A32_TYPELESS,
	R32_TYPELESS,
	
	Max
};

/**
 * @brief Get the storage size of one pixel for an uncompressed texture format.
 * @return Bytes per pixel, or 0 for unknown and block-compressed formats.
 */
constexpr uint8_t GetTextureFormatBytesPerPixel(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::R8_UNORM:
	case RHITextureFormat::R8_SNORM:
	case RHITextureFormat::R8_UINT:
	case RHITextureFormat::R8_SINT:
	case RHITextureFormat::R8_SRGB:
		return 1;

	case RHITextureFormat::R16_UNORM:
	case RHITextureFormat::R16_SNORM:
	case RHITextureFormat::R16_UINT:
	case RHITextureFormat::R16_SINT:
	case RHITextureFormat::R16_FLOAT:
	case RHITextureFormat::R8G8_UNORM:
	case RHITextureFormat::R8G8_SNORM:
	case RHITextureFormat::R8G8_UINT:
	case RHITextureFormat::R8G8_SINT:
	case RHITextureFormat::R8G8_SRGB:
	case RHITextureFormat::B5G6R5_UNORM:
	case RHITextureFormat::B5G5R5A1_UNORM:
	case RHITextureFormat::B4G4R4A4_UNORM:
	case RHITextureFormat::D16_UNORM:
		return 2;

	case RHITextureFormat::R16G16_UNORM:
	case RHITextureFormat::R16G16_SNORM:
	case RHITextureFormat::R16G16_UINT:
	case RHITextureFormat::R16G16_SINT:
	case RHITextureFormat::R16G16_FLOAT:
	case RHITextureFormat::R8G8B8A8_UNORM:
	case RHITextureFormat::R8G8B8A8_SNORM:
	case RHITextureFormat::R8G8B8A8_UINT:
	case RHITextureFormat::R8G8B8A8_SINT:
	case RHITextureFormat::R8G8B8A8_SRGB:
	case RHITextureFormat::R10G10B10A2_UNORM:
	case RHITextureFormat::R10G10B10A2_UINT:
	case RHITextureFormat::R11G11B10_FLOAT:
	case RHITextureFormat::B8G8R8A8_UNORM:
	case RHITextureFormat::B8G8R8A8_SRGB:
	case RHITextureFormat::B8G8R8X8_UNORM:
	case RHITextureFormat::B8G8R8X8_SRGB:
	case RHITextureFormat::D24_UNORM_S8_UINT:
	case RHITextureFormat::D32_FLOAT:
	case RHITextureFormat::R8G8B8A8_TYPELESS:
	case RHITextureFormat::R32_TYPELESS:
		return 4;

	case RHITextureFormat::R32G32_UINT:
	case RHITextureFormat::R32G32_SINT:
	case RHITextureFormat::R32G32_FLOAT:
	case RHITextureFormat::R16G16B16A16_UNORM:
	case RHITextureFormat::R16G16B16A16_SNORM:
	case RHITextureFormat::R16G16B16A16_UINT:
	case RHITextureFormat::R16G16B16A16_SINT:
	case RHITextureFormat::R16G16B16A16_FLOAT:
	case RHITextureFormat::D32_FLOAT_S8X24_UINT:
	case RHITextureFormat::R16G16B16A16_TYPELESS:
		return 8;

	case RHITextureFormat::R32G32B32_UINT:
	case RHITextureFormat::R32G32B32_SINT:
	case RHITextureFormat::R32G32B32_FLOAT:
		return 12;

	case RHITextureFormat::R32G32B32A32_UINT:
	case RHITextureFormat::R32G32B32A32_SINT:
	case RHITextureFormat::R32G32B32A32_FLOAT:
	case RHITextureFormat::R32G32B32A32_TYPELESS:
		return 16;

	default:
		return 0;
	}
}

/**
 * @brief Get the storage size of one 4x4 block for a BC texture format.
 * @return Bytes per block, or 0 for non-BC and unknown formats.
 */
constexpr uint8_t GetTextureFormatBytesPerBlock(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::BC1_UNORM:
	case RHITextureFormat::BC1_UNORM_SRGB:
	case RHITextureFormat::BC4_UNORM:
	case RHITextureFormat::BC4_SNORM:
		return 8;

	case RHITextureFormat::BC2_UNORM:
	case RHITextureFormat::BC2_UNORM_SRGB:
	case RHITextureFormat::BC3_UNORM:
	case RHITextureFormat::BC3_UNORM_SRGB:
	case RHITextureFormat::BC5_UNORM:
	case RHITextureFormat::BC5_SNORM:
	case RHITextureFormat::BC6H_UF16:
	case RHITextureFormat::BC6H_SF16:
	case RHITextureFormat::BC7_UNORM:
	case RHITextureFormat::BC7_UNORM_SRGB:
		return 16;

	default:
		return 0;
	}
}

enum class RHITextureFormatStorageType : uint8_t
{
	Unsupported,
	PerPixel,
	PerBlock
};

/**
 * @brief Determine whether a format uses per-pixel or block-compressed storage.
 */
constexpr RHITextureFormatStorageType GetTextureFormatStorageType(RHITextureFormat Format)
{
	if (GetTextureFormatBytesPerBlock(Format) != 0)
		return RHITextureFormatStorageType::PerBlock;
	if (GetTextureFormatBytesPerPixel(Format) != 0)
		return RHITextureFormatStorageType::PerPixel;
	return RHITextureFormatStorageType::Unsupported;
}

/**
 * @brief 判断格式是否有深度/模板分量
 * @param Format
 * @return
 */
inline bool IsDepthFormat(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::D16_UNORM:
	case RHITextureFormat::D24_UNORM_S8_UINT:
	case RHITextureFormat::D32_FLOAT:
	case RHITextureFormat::D32_FLOAT_S8X24_UINT:
		return true;
	default:
		return false;
	}
}

/**
 * @brief 判断格式是否有模板分量
 * @param Format
 * @return
 */
inline bool IsStencilFormat(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::D24_UNORM_S8_UINT:
	case RHITextureFormat::D32_FLOAT_S8X24_UINT:
		return true;
	default:
		return false;
	}
}

/**
 * @brief 判断格式是否压缩
 * @param Format
 * @return
 */
inline bool IsCompressedFormat(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::BC1_UNORM:
	case RHITextureFormat::BC1_UNORM_SRGB:
	case RHITextureFormat::BC2_UNORM:
	case RHITextureFormat::BC2_UNORM_SRGB:
	case RHITextureFormat::BC3_UNORM:
	case RHITextureFormat::BC3_UNORM_SRGB:
	case RHITextureFormat::BC4_UNORM:
	case RHITextureFormat::BC4_SNORM:
	case RHITextureFormat::BC5_UNORM:
	case RHITextureFormat::BC5_SNORM:
	case RHITextureFormat::BC6H_UF16:
	case RHITextureFormat::BC6H_SF16:
	case RHITextureFormat::BC7_UNORM:
	case RHITextureFormat::BC7_UNORM_SRGB:
		return true;
	default:
		return false;
	}
}

/**
 * @brief What a texture will be used for over its whole lifetime.
 *
 * Stated by the caller at creation time because neither backend lets usage be added later:
 * Vulkan fixes VK_IMAGE_USAGE_* inside VkImageCreateInfo, D3D12 fixes D3D12_RESOURCE_FLAG_*
 * inside the resource description. Deriving it from InitialState would be a guess, and a wrong
 * guess fails at draw time on one backend only - which is exactly what this layer exists to
 * prevent.
 */
enum class TextureUsage : uint32_t
{
    None            = 0,
    ShaderResource  = 0x1,   // Read by a shader (sampled)
    RenderTarget    = 0x2,   // Color attachment
    DepthStencil    = 0x4,   // Depth and/or stencil attachment
    UnorderedAccess = 0x8,   // Read-write inside a shader
    CopySource      = 0x10,  // Source of a transfer
    CopyDest        = 0x20,  // Destination of a transfer
};
ENUM_CLASS_FLAGS(TextureUsage);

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

/**
 * @brief
 */
enum class BufferBindFlag : uint32_t
{
	None           = 0,			 // 无绑定标志
	VertexBuffer   = 0x1 << 0,   // 顶点缓冲区
	IndexBuffer    = 0x1 << 1,   // 索引缓冲区
	ConstantBuffer = 0x1 << 2,   // 常量缓冲区
	ShaderResource = 0x1 << 3,   // 着色器资源视图 (SRV)
	UnorderedAccess= 0x1 << 4,   // 无序访问视图 (UAV)
	RenderTarget   = 0x1 << 5,   // 渲染目标
	DepthStencil   = 0x1 << 6,   // 深度模板
	StreamOutput   = 0x1 << 7,   // 流输出
};
ENUM_CLASS_FLAGS(BufferBindFlag);

/**
 * @brief
 */
enum class RHIPrimitiveTopology : uint8_t
{
	Undefined,
	PointList,
	LineList,
	LineStrip,
	TriangleList,
	TriangleStrip,
	LineListAdj,
	LineStripAdj,
	TriangleListAdj,
	TriangleStripAdj,
	ControlPointPatchList
};

/**
 * @brief
 */
enum class RHIIndexFormat : uint8_t
{
	Uint16,
	Uint32
};
	
/**
 * @brief
 */
enum class InputClassification : uint8_t
{
	PerVertexData   = 0,  // 每顶点数据
	PerInstanceData = 1   // 每实例数据
};

/**
 * @brief
 */
struct RHIRect
{
	float left;
	float top;
	float right;
	float bottom;
};

/**
 * @brief
 */
struct RHIViewport
{
	float topLeftX;
	float topLeftY;
	float width;
	float height;
	float minDepth;
	float maxDepth;
};

/**
 * @brief
 */
enum class RHIClearFlags : uint8_t
{
    None = 0,
    Depth = 1 << 0,      			// 0b0001 (1)
    Stencil = 1 << 1,    			// 0b0010 (2)
    DepthStencil = Depth | Stencil  // 0b0011 (3)
};
ENUM_CLASS_FLAGS(RHIClearFlags);

/**
 * @brief How an attachment is treated when a rendering scope begins.
 *
 * Vulkan maps these straight to VkAttachmentLoadOp. D3D12 has no render-pass concept, so the
 * backend translates them into commands: Load emits nothing, Clear emits ClearRenderTargetView /
 * ClearDepthStencilView. DontCare is an explicit permission to keep the previous contents on
 * D3D12 (which cannot express "discard") and is a real discard hint on Vulkan.
 */
enum class RHILoadOp : uint8_t
{
    Load = 0,       // Preserve the previous contents
    Clear = 1,      // Clear to the value carried by the attachment description
    DontCare = 2    // Contents are undefined; the backend may skip loading them
};

/**
 * @brief How an attachment is treated when a rendering scope ends.
 */
enum class RHIStoreOp : uint8_t
{
    Store = 0,      // Keep the rendered contents
    DontCare = 1    // Contents may be discarded after the scope
};

/**
 * @brief
 */
enum class ShaderType : uint8_t
{
	Vertex,
	Pixel,
	Geometry,
	Hull,
	Domain,
	Compute
	// More ...
};

/**
 * @brief 根参数类型。
 * 根签名描述 Shader 的资源布局，包括描述符表、常量缓冲区、CBV、SRV、UAV 等。
 */
enum class RootParameterType : uint8_t
{
	DescriptorTable,
	Constants,
	CBV,
	SRV,
	UAV
};

/**
 * @brief 描述符表类型。采样器只能在描述符表中使用。
 */
enum class DescriptorRangeType : uint32_t
{
    SRV     = 0,  // 着色器资源视图（纹理、结构化缓冲区等） - 只读
    UAV     = 1,  // 无序访问视图 - 可读写
    CBV     = 2,  // 常量缓冲区视图
    Sampler = 3,  // 采样器（纹理采样状态）
};

/**
 * @brief
 */
enum class RootSignatureFlags : uint32_t
{
	None = 0, // None - default

	// ===== Pipeline state control =====
	AllowInputAssemblerInputLayout = 0x1,
	AllowStreamOutput = 0x2,

	// ===== Stage access control =====
    DenyVertexShaderRootAccess       = 0x4,    // Prohibit VS 
    DenyHullShaderRootAccess         = 0x8,    // Prohibit HS
    DenyDomainShaderRootAccess       = 0x10,   // Prohibit DS
    DenyGeometryShaderRootAccess     = 0x20,   // Prohibit GS
    DenyPixelShaderRootAccess        = 0x40,   // Prohibit PS
    DenyComputeShaderRootAccess      = 0x200,  // Prohibit CS

	// ===== Mesh Shading pipeline =====
	AllowAmplificationShaderRootAccess  = 0x80, // Allow AM（放大着色器）
	AllowMeshShaderRootAccess        	= 0x100, // Allow MS（网格着色器）
};
ENUM_CLASS_FLAGS(RootSignatureFlags);

/**
 * @brief
 */
enum class ShaderVisibility : uint8_t
{
    None = 0, 	           // None
    All = 1, 	           // Visible in all stages
    Vertex = 2,            // Vertex shader only
    Hull = 3,              // Hull shader only
    Domain = 4,            // Domain shader only
    Geometry = 5,          // Geometry shader only
    Pixel = 6,             // Pixel shader only
    Amplification = 7,     // Amplification shader only
    Mesh = 8,              // Mesh shader only
    Compute = 9,           // Compute shader only
};

/**
 * @brief Resource Barrier Type.
 */
enum class ResourceBarrierType : uint8_t
{
	Transition,  // Transition Barrier
	Aliasing,    // Aliasing Barrier
	UAV          // UAVBarrier
};

/**
 * @brief Resource Type.
 */
enum class BarrierResourceType : uint8_t
{
	Texture, // Texture
	Buffer  // Buffer
};

/**
 * @brief Resource Barrier Flags.
 */
enum class ResourceBarrierFlags : uint8_t
{
	None       = 0,
	BeginOnly  = 0x1,  // Begin Only Barrier
	EndOnly    = 0x2   // End Only Barrier
};
ENUM_CLASS_FLAGS(ResourceBarrierFlags);

}
