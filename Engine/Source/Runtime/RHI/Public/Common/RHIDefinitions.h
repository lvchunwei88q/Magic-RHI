#pragma once
#include "RHIConfig.h"
#include "RHITypes.h"
#include <memory>
#include <limits>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#define UINT_INITIAL_VALUE 0

namespace RHI
{
/**
 * @brief Native Window Handle
 *
 * Field names carry no platform meaning; the platform decides what each one points at:
 * - Windows: `Window` = HWND, `Instance` = HINSTANCE
 * - Wayland: `Window` = wl_surface*, `Instance` = wl_display*
 *
 * The caller fills both from its windowing layer (PLFW), and the backend that cannot use the pair
 * it is given must say so instead of reinterpreting the fields.
 */
struct NativeWindowHandle {
    uint64_t Window   = 0;
    uint64_t Instance = 0;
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
 * @brief Swap Chain Description.
 */
struct SwapChainDesc
{
    NativeWindowHandle WindowHandle;
    uint32_t Width      = UINT_INITIAL_VALUE;
    uint32_t Height     = UINT_INITIAL_VALUE;
    /**
     * @brief Whether presenting waits for the vertical blank.
     *
     * This is a behaviour contract, not a frame rate promise:
     * - true : both backends wait for the vertical blank, the frame rate is capped at the display
     *          refresh rate and nothing tears.
     * - false: both backends try to keep presenting without blocking. That means tearing is allowed
     *          (D3D12 with DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING, Vulkan with IMMEDIATE) or, when tearing
     *          is unavailable, the queued frame is dropped instead (Vulkan MAILBOX).
     *
     * Window mode still hands the picture to the desktop compositor, so "false" is best effort: if a
     * backend cannot deliver it, it emits a warning at swap chain creation instead of silently
     * behaving like "true".
     */
    bool VSync = false;

    /**
     * @brief Requested depth of the swap chain. See RHISwapChainDepth for what each value buys.
     * @note A request, not a promise: a backend may ignore it entirely (D3D12 currently does).
     *       Query ISwapChain::GetBackBufferCount() for the real count and size every per-image
     *       resource from it.
     */
    RHISwapChainDepth Depth = RHISwapChainDepth::Default;
};

/**
 * @brief Graphics Queue Requirements.
 */
struct GraphicsQueueRequirements
{
    // Since each backend requires different parameters, we leave it to each backend to implement.
    virtual RHIType GetType() const = 0;

    GraphicsQueueRequirements(){}
    virtual ~GraphicsQueueRequirements() = default;
};

/**
 * @brief Resource Transition Barrier Description.
 */
struct ResourceTransitionBarrier
{
	class RHIResource* 			pResource       = nullptr;     // Resource Pointer
	uint32_t           			Subresource     = UINT_INITIAL_VALUE;   // Subresource Index (-1 for all)
	RHIResourceState            StateBefore     = RHIResourceState::Common;   // State Before Transition
	RHIResourceState            StateAfter      = RHIResourceState::Common;    // State After Transition
};

/**
 * @brief Resource Aliasing Barrier Description.
 */
struct ResourceAliasingBarrier
{
	class RHIResource* pResourceBefore = nullptr;  // Resource Before Transition
	class RHIResource* pResourceAfter  = nullptr;   // Resource After Transition
};

/**
 * @brief UAV Barrier Description.
 */
struct ResourceUAVBarrier
{
	class RHIResource* pResource = nullptr;  // UAV Resource（can be nullptr）
};

/**
 * @brief Resource Barrier Description.
 */
struct BarrierDesc
{
	ResourceBarrierType   Type 			    = ResourceBarrierType::Transition;
	BarrierResourceType   ResourceType 		= BarrierResourceType::Buffer;
	ResourceBarrierFlags  Flags 			= ResourceBarrierFlags::None;
	union
	{
		ResourceTransitionBarrier Transition;
		ResourceAliasingBarrier   Aliasing;
		ResourceUAVBarrier        UAV;
	};
};

/**
 * @brief Rasterizer state description.
 *
 * Only fields that both backends can honour are exposed. D3D11 leftovers with no D3D12
 * counterpart (ScissorEnable, LineWidth) and line-anti-aliasing switches that require a Vulkan
 * extension (MultisampleEnable, AntialiasedLineEnable) are deliberately absent: exposing them
 * would let callers configure something one backend silently drops.
 *
 * Depth bias is enabled by the values, not by a flag: D3D12 has no DepthBiasEnable and applies
 * the bias whenever DepthBias or SlopeScaledDepthBias is non-zero, which the Vulkan backend
 * mirrors through depthBiasEnable.
 */
struct RasterizerStateDesc
{
	RHIFillMode FillMode                = RHIFillMode::Solid;    // Polygon Fill Pattern
	RHICullMode CullMode                = RHICullMode::Back;     // Back Face Culling
	bool FrontCounterClockwise          = false;                 // Front Face Is Counter-Clockwise
	int32_t DepthBias                   = 0;                     // Constant Depth Bias (non-zero enables)
	float DepthBiasClamp                = 0.0f;                  // Depth Bias Clamp
	float SlopeScaledDepthBias          = 0.0f;                  // Slope-Scaled Depth Bias
	bool DepthClipEnable                = true;                  // Depth Clipping (FALSE is equivalent to Vulkan's depthClamp)
};

/**
 * @brief Per-render-target blend description.
 */
struct RenderTargetBlendDesc
{
	bool BlendEnable                        = false;
	RHIBlendFactor SrcColorBlendFactor      = RHIBlendFactor::One;
	RHIBlendFactor DestColorBlendFactor     = RHIBlendFactor::Zero;
	RHIBlendOp ColorBlendOp                 = RHIBlendOp::Add;
	RHIBlendFactor SrcAlphaBlendFactor      = RHIBlendFactor::One;
	RHIBlendFactor DestAlphaBlendFactor     = RHIBlendFactor::Zero;
	RHIBlendOp AlphaBlendOp                 = RHIBlendOp::Add;
	RHIColorWriteMask ColorWriteMask        = RHIColorWriteMask::All;
};

/**
 * @brief Blend state description（D3D12_BLEND_DESC / VkPipelineColorBlendStateCreateInfo）。
 */
struct BlendStateDesc
{
	bool AlphaToCoverageEnable      = false;
	bool IndependentBlendEnable     = false;
	RenderTargetBlendDesc RenderTarget[MAX_RENDER_TARGETS] = {};
};

/**
 * @brief Stencil face description（D3D12_DEPTH_STENCILOP_DESC）。
 */
struct StencilOpDesc
{
	RHIStencilOp StencilFailOp      = RHIStencilOp::Keep;        // Stencil Test Fail
	RHIStencilOp StencilDepthFailOp = RHIStencilOp::Keep;        // Stencil Pass, Depth Fail
	RHIStencilOp StencilPassOp      = RHIStencilOp::Keep;        // All Pass
	RHICompareFunc StencilFunc      = RHICompareFunc::Always;    // Stencil Compare Function
};

/**
 * @brief Depth-stencil state description.
 * D3D12 and Vulkan both take this as a value embedded in the pipeline description,
 * so there is no state object to create or release.
 */
struct DepthStencilStateDesc
{
	bool DepthEnable                = true;                      // Depth testing enable
	bool DepthWriteEnable           = true;                      // Depth writing enable
	RHICompareFunc DepthFunc        = RHICompareFunc::Less;      // depth comparison function
	bool StencilEnable              = false;                     // Stencil testing enable
	uint8_t StencilReadMask         = 0xFF;                      // stencil read mask
	uint8_t StencilWriteMask        = 0xFF;                      // stencil write mask
	StencilOpDesc FrontFace{};                                   // front face stencil operations
	StencilOpDesc BackFace{};                                    // back face stencil operations
};

/**
 * @brief Render area of a rendering scope.
 *
 * Width or Height of zero means "the full extent of the attachments": Vulkan takes the size from
 * the first attachment, D3D12 passes a null rect, which also clears the whole resource.
 */
struct RHIRenderArea
{
	uint32_t X      = UINT_INITIAL_VALUE;   // Offset X
	uint32_t Y      = UINT_INITIAL_VALUE;   // Offset Y
	uint32_t Width  = UINT_INITIAL_VALUE;   // 0 = full attachment width
	uint32_t Height = UINT_INITIAL_VALUE;   // 0 = full attachment height
};

/**
 * @brief One color attachment of a rendering scope.
 */
struct RHIRenderAttachmentDesc
{
	class RHIRenderTargetView* pView = nullptr;                     // Attachment view
	RHILoadOp  LoadOp  = RHILoadOp::Load;                           // Load / Clear / DontCare
	RHIStoreOp StoreOp = RHIStoreOp::Store;                         // Store / DontCare
	float ClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };               // Used when LoadOp is Clear
};

/**
 * @brief Depth-stencil attachment of a rendering scope.
 *
 * A null pView means the scope has no depth-stencil attachment; in that case every other field
 * must keep its default, otherwise the description contradicts itself.
 */
struct RHIDepthStencilAttachmentDesc
{
	class RHIDepthStencilView* pView = nullptr;                     // Attachment view (nullptr = none)
	RHILoadOp  DepthLoadOp      = RHILoadOp::Load;                  // Depth load operation
	RHIStoreOp DepthStoreOp     = RHIStoreOp::Store;                // Depth store operation
	RHILoadOp  StencilLoadOp    = RHILoadOp::Load;                  // Stencil load operation
	RHIStoreOp StencilStoreOp   = RHIStoreOp::Store;                // Stencil store operation
	float   ClearDepth          = 1.0f;                             // Used when DepthLoadOp is Clear
	uint8_t ClearStencil        = 0;                                // Used when StencilLoadOp is Clear
	// Whether the depth format really carries a stencil aspect. This cannot be derived from the
	// view, and both backends need it: Vulkan must not hand over a stencil attachment for a
	// depth-only format, and D3D12 must not set D3D12_CLEAR_FLAG_STENCIL on it.
	bool HasStencil             = false;
};

/**
 * @brief Explicit rendering scope description.
 *
 * This is the contract that replaces the implicit "OMSetRenderTargets starts a render pass"
 * behaviour on Vulkan: the scope is opened and closed by the caller, so load/store operations,
 * clear values and the render area are stated once instead of being inferred.
 */
struct RHIRenderingDesc
{
	uint32_t NumColorAttachments = UINT_INITIAL_VALUE;                                  // 0..MAX_RENDER_TARGETS
	RHIRenderAttachmentDesc ColorAttachments[MAX_RENDER_TARGETS] = {};                   // Color attachments
	RHIDepthStencilAttachmentDesc DepthStencil{};                                        // Optional depth-stencil
	RHIRenderArea RenderArea{};                                                          // 0 size = full extent
};

/**
 * @brief Texture Description.
 *
 * Width/Height are required. Depth, MipLevels, ArrayLayers and SampleCount accept zero as
 * "one", matching GetTextureSizeInBytes.
 */
struct TextureDesc
{
    RHITextureFormat Format = RHITextureFormat::Unknown;
    uint32_t Width          = UINT_INITIAL_VALUE;
    uint32_t Height         = UINT_INITIAL_VALUE;
    uint32_t Depth          = UINT_INITIAL_VALUE;
    uint32_t MipLevels      = UINT_INITIAL_VALUE;
    uint32_t ArrayLayers    = UINT_INITIAL_VALUE;
    uint32_t SampleCount    = UINT_INITIAL_VALUE;
    uint32_t SampleQuality  = UINT_INITIAL_VALUE;
    uint32_t Flags          = UINT_INITIAL_VALUE;
    /**
     * @brief What the texture will be used for over its lifetime.
     *
     * Decides the resource flags / image usage bits at creation, which cannot be widened later.
     */
    TextureUsage Usage      = TextureUsage::None;
    /**
     * @brief The state the texture is created in and therefore holds before the first barrier.
     */
    RHIResourceState InitialState = RHIResourceState::Common;
};

/**
 * @brief How many mip levels a texture of this size can hold before it reaches 1x1.
 *
 * Shared by both backends so "MipLevels is too large" is decided by one rule, not two.
 */
constexpr uint32_t GetMaxTextureMipLevels(uint32_t Width, uint32_t Height)
{
    uint32_t levels = 1;
    uint32_t extent = Width > Height ? Width : Height;
    while (extent > 1)
    {
        extent >>= 1;
        ++levels;
    }
    return levels;
}

/**
 * @brief Calculate the tightly packed storage size of a texture and all its mip levels.
 * Zero-valued optional dimensions/counts are treated as one.
 */
constexpr uint64_t GetTextureSizeInBytes(const TextureDesc& Desc)
{
    // Get the bytes per pixel and bytes per block for the texture format
    const uint64_t bytesPerPixel = GetTextureFormatBytesPerPixel(Desc.Format);
    const uint64_t bytesPerBlock = GetTextureFormatBytesPerBlock(Desc.Format);
    if (Desc.Width == 0 || Desc.Height == 0 || (bytesPerPixel == 0 && bytesPerBlock == 0))
        return 0;

    const uint32_t mipLevels = Desc.MipLevels == 0 ? 1 : Desc.MipLevels;
    const uint32_t depth = Desc.Depth == 0 ? 1 : Desc.Depth;
    const uint32_t arrayLayers = Desc.ArrayLayers == 0 ? 1 : Desc.ArrayLayers;
    const uint32_t sampleCount = Desc.SampleCount == 0 ? 1 : Desc.SampleCount;
    const auto mipDimension = [](uint32_t dimension, uint32_t mip) constexpr
    {
        if (mip >= 32)
            return 1u;
        const uint32_t mipDimension = dimension >> mip;
        return mipDimension == 0 ? 1u : mipDimension;
    };
    uint64_t totalSize = 0;

    // Calculate the size of each mip level and accumulate
    for (uint32_t mip = 0; mip < mipLevels; ++mip)
    {
        const uint32_t width = mipDimension(Desc.Width, mip);
        const uint32_t height = mipDimension(Desc.Height, mip);
        const uint32_t mipDepth = mipDimension(depth, mip);
        const uint64_t blocksWide = bytesPerBlock == 0 ? width : width / 4 + (width % 4 != 0);
        const uint64_t blocksHigh = bytesPerBlock == 0 ? height : height / 4 + (height % 4 != 0);

        uint64_t mipSize = bytesPerBlock == 0 ? bytesPerPixel : bytesPerBlock;
        const uint64_t factors[] = { blocksWide, blocksHigh, mipDepth, arrayLayers, sampleCount };
        for (uint64_t factor : factors)
        {
            if (factor != 0 && mipSize > (std::numeric_limits<uint64_t>::max)() / factor)
                return 0;
            mipSize *= factor;
        }

        if (totalSize > (std::numeric_limits<uint64_t>::max)() - mipSize)
            return 0;
        totalSize += mipSize;

        if (mip + 1 < mipLevels && width == 1 && height == 1 && mipDepth == 1)
            return 0;
    }

    return totalSize;
}

/**
 * @brief Input Element Description.
 */
struct InputElementDesc
{
	const char* SemanticName                = nullptr;           		    // Semantic Name
	uint32_t SemanticIndex                  = UINT_INITIAL_VALUE;           // Semantic Index
	RHITextureFormat Format                 = RHITextureFormat::Unknown;    // Data Format
	uint32_t InputSlot                      = UINT_INITIAL_VALUE;           // Input Slot Index（0-15）
	uint32_t AlignedByteOffset              = UINT_INITIAL_VALUE;           // Aligned Byte Offset（use APPDEND_ALIGNED_ELEMENT to calculate）
	InputClassification InputSlotClass;                                     // Input Classification
	uint32_t InstanceDataStepRate           = UINT_INITIAL_VALUE;           // Instance Data Step Rate
	// Tell the image API to automatically calculate the current data next to the next data, but this constant's 'alignment' behavior might vary slightly across different graphics APIs.
    // In Direct3D, it usually takes packing/alignment requirements into account (for example, some hardware requires 4-byte alignment).
	static constexpr uint32_t APPEND_ALIGNED_ELEMENT = 0xFFFFFFFF;
};

/**
 * @brief SPIR-V Resource Description.
 * This struct is used to describe the data layout in a buffer.
 */
struct SPIRVResource {
    std::string name;                                       // Resource Name
    uint32_t binding = UINT_INITIAL_VALUE;                  // binding Index (corresponding HLSL register)
    uint32_t set = UINT_INITIAL_VALUE;                      // set Index (corresponding HLSL space)
    uint32_t size = UINT_INITIAL_VALUE;                     // Resource Size（bytes）
    bool isConstantBuffer;                                  // Is Constant Buffer Resource
    bool isTexture;                                         // Is Texture Resource
    bool isSampler;                                         // Is Sampler Resource
    std::vector<std::pair<std::string, uint32_t>> members;  // Member Variables
};

/**
 * @brief SPIR-V Reflection Information.
 * This struct is used to store the reflection information of SPIR-V.
 */
struct SPIRVReflection {
    std::string entryPoint;
    std::vector<SPIRVResource> resources;
    std::unordered_map<uint32_t, std::vector<SPIRVResource>> resourcesBySet; // Group resources by set (space)
    uint32_t totalConstantBufferSize = 0;
};

/**
 * @brief Shader Macro Description.
 * This struct is used to describe a shader macro.
 */
struct ShaderMacro
{
    // Macro Name
    std::string name;
    // Macro Definition
    std::string definition;
};

/**
 * @brief Shader Compile Options.
 * This struct is used to store the compile options of a shader.
 */
struct ShaderCompileOptions {
    std::string entryPoint = "main";
    std::string targetProfile = "xxx_6_0";  // vs_6_0, ps_6_0, cs_6_0
    // Whether to optimize the shader
    bool optimize = true;
    // Whether to enable debug info
    bool debugInfo = false;
    // Whether to enable 16-bit types - Reduce precision to save bandwidth
    bool enable16BitTypes = false;
    // Whether to enable matrix packing
    bool enableMatrixPacking = false;

    // Macros to define
    std::vector<ShaderMacro> Macros;
    // Include Paths - Add some custom paths to include files from
    std::vector<std::string> includePaths;
    // HLSL Version
    static constexpr const char* DEFAULT_HLSL_VERSION = "2021";
};

/**
 * @brief
 */
struct ShaderCompileOptionInternal : public ShaderCompileOptions
{
    // Target Compiler mode (SPIR-V or HLSL)
    std::string targetCompilerMode = "-spirv";
    // Target SPIR-V environment (vulkan1.0 or vulkan1.3)
    std::string SPIR_V_TargetEnv = "vulkan1.0";

    /**
     * @brief
     */
    ShaderCompileOptionInternal() = default;
    /**
     * @brief
     * @param options
     */
    ShaderCompileOptionInternal(const ShaderCompileOptions& options) : ShaderCompileOptions(options) {}
};

// ========================================================== Post-Process Args
/**
 * @brief
 */
struct ShaderPostProcessArgs {
    RHIResourceType ShaderType;

    /**
     * @brief
     * @return
     */
    virtual bool IsValid() const = 0;

    /**
     * @brief
     */
    ShaderPostProcessArgs() = default;
    /**
     * @brief
     * @param type
     */
    explicit ShaderPostProcessArgs(RHIResourceType type) : ShaderType(type) {}
    /**
     * @brief
     */
    virtual ~ShaderPostProcessArgs() = default;
};

/**
 * @brief
 */
struct VertexShaderPostProcessArgs : public ShaderPostProcessArgs
{
    std::vector<InputElementDesc> inputLayout;

    /**
     * @brief
     * @return
     */
    bool IsValid() const override { return inputLayout.size() > 0; }
    /**
     * @brief
     */
    VertexShaderPostProcessArgs() : ShaderPostProcessArgs(RHIResourceType::RRT_VertexShader) {}
    /**
     * @brief
     * @param inputLayout
     */
    VertexShaderPostProcessArgs(const std::vector<InputElementDesc>& inputLayout) : inputLayout(inputLayout), ShaderPostProcessArgs(RHIResourceType::RRT_VertexShader) {}
};
/**
 * @brief
 */
struct PixelShaderPostProcessArgs : public ShaderPostProcessArgs
{
    // NOT
    /**
     * @brief
     * @return
     */
    bool IsValid() const override { return true; }
    /**
     * @brief
     */
    PixelShaderPostProcessArgs() : ShaderPostProcessArgs(RHIResourceType::RRT_PixelShader) {};
};
/**
 * @brief
 */
struct ComputeShaderPostProcessArgs : public ShaderPostProcessArgs
{
    // NOT
    /**
     * @brief
     * @return
     */
    bool IsValid() const override { return true; }
    /**
     * @brief
     */
    ComputeShaderPostProcessArgs() : ShaderPostProcessArgs(RHIResourceType::RRT_ComputeShader) {};
};
/**
 * @brief
 */
struct GeometryShaderPostProcessArgs : public ShaderPostProcessArgs
{
    // NOT
    /**
     * @brief
     * @return
     */
    bool IsValid() const override { return true; }
    /**
     * @brief
     */
    GeometryShaderPostProcessArgs() : ShaderPostProcessArgs(RHIResourceType::RRT_GeometryShader) {};
};
// ...
// ==========================================================

/**
 * @brief Shader Compile Result.
 */
struct ShaderCompileResult {
    bool success = false;           // compile success
    std::vector<uint8_t> byteCode;    // shader byte code
    std::string errorMessage;       // error msg
    std::string warningMessage;     // warning msg
    size_t bytecodeSize = 0;        // bytecode size
};

/**
 * @brief Shader Compile Source Description.
 */
struct ShaderCompileSource
{
    /**
     * @brief
     */
    enum class SourceType {
        SourcePath = 1,
        SourceCode = 2,
    };
    std::string sourceDescription;
    SourceType sourceType = SourceType::SourcePath;
    std::shared_ptr<ShaderPostProcessArgs> postProcessArgs;
};

/**
 * @brief Shader Pipeline Generation Mode.
 */
struct ShaderPipelineGenerationMode {
    /**
     * @brief
     */
    enum class ReflectionGenerationMode : uint8_t {
        Use_InitialCompileCache = 1,
        Use_CompileResultCache = 2,
        Use_SourceCacheCompile = 3,
    };
    /**
     * @brief
     */
    enum class ShaderSaveMode : uint8_t {
        Use_UINT8 = 1,
        Use_UINT32 = 2,
    };
    ReflectionGenerationMode generationMode = ReflectionGenerationMode::Use_InitialCompileCache;
    ShaderSaveMode saveMode = ShaderSaveMode::Use_UINT8;
};

/**
 * @brief Create Shader Description.
 */
struct CreateShaderDesc
{   
    // Shader Entry Point
    std::string entryPoint = "main";
    // Shader Byte Code
    std::variant<std::vector<uint8_t>, std::vector<uint32_t>> byteCode;

    /**
     * @brief
     * @return
     */
    const std::vector<uint8_t>& GetUINT8ByteCode() const {
        return std::get<std::vector<uint8_t>>(byteCode);
    }
    /**
     * @brief
     * @return
     */
    const std::vector<uint32_t>& GetUINT32ByteCode() const {
        return std::get<std::vector<uint32_t>>(byteCode);
    }
};
}
