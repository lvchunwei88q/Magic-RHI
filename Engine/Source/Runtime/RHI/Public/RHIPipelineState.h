#pragma once
#include "Common/RHI_API.h"
#include "Common/RHIDefinitions.h"
#include "Common/RHITypes.h"
#include "Common/RHITextureFormat.h"
#include "Common/RHIConfig.h"
#include <Utilities/EnumClassFlags.h>
#include <Common/Checker.h>
#include <cstdint>

namespace RHI
{
    class Device; // forward declaration

    // for forward declaration of Resources
    class RHIRootSignature;
    class RHIComputeShader;

    class RHIDomainShader;
    class RHIHullShader;
    class RHIVertexShader;
    class RHIPixelShader;
    class RHIGeometryShader;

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
     * @brief
     */
    struct GraphicsPipelineStateDesc
    {
        RHIRootSignature* pRootSignature = nullptr;
        
        InputElementDesc* pInputElementDesc = nullptr;
        uint32_t NumInputElements = 0; 
        
        RHIVertexShader* pVertexShader = nullptr;
        RHIPixelShader* pPixelShader = nullptr;
        RHIGeometryShader* pGeometryShader = nullptr;
        RHIHullShader* pHullShader = nullptr;
        RHIDomainShader* pDomainShader = nullptr;

        // Fixed-function state is passed by value: neither D3D12 nor Vulkan owns a
        // depth-stencil / blend / rasterizer state object, both embed these descriptions
        // directly in the pipeline description.
        RasterizerStateDesc RasterizerState{};
        BlendStateDesc BlendState{};
        DepthStencilStateDesc DepthStencilState{};

        uint32_t NumRenderTargets = 0;
        RHITextureFormat RenderTargetFormats[MAX_RENDER_TARGETS] = {};
        RHITextureFormat DepthStencilFormat = RHITextureFormat::Unknown;
    };

    /**
     * @brief Validate the depth-stencil configuration before a backend turns it into a pipeline.
     *
     * The RHI does not repair the caller's configuration. A pipeline that asks for depth testing
     * while declaring no depth format is a caller bug: silently switching the test off would hide
     * it until the frame looks wrong, and each backend would have to guess the same way. Every
     * contradiction throws instead, with the offending field named in the message.
     */
    inline void ValidateDepthStencilState(const GraphicsPipelineStateDesc& Desc)
    {
        const DepthStencilStateDesc& State = Desc.DepthStencilState;
        const bool hasDepthAttachment = Desc.DepthStencilFormat != RHITextureFormat::Unknown;

        if (hasDepthAttachment && !IsDepthFormat(Desc.DepthStencilFormat))
        {
            ThrowErrorMessage("GraphicsPipelineStateDesc: DepthStencilFormat is not a depth format");
        }

        if (State.DepthEnable && !hasDepthAttachment)
        {
            ThrowErrorMessage("GraphicsPipelineStateDesc: DepthStencilState.DepthEnable is true but DepthStencilFormat is Unknown; "
                              "declare a depth format or set DepthEnable to false");
        }

        // D3D12 and Vulkan both ignore the write mask while the test is off. It is API-legal, but it
        // always means the caller forgot to enable the test, so report it instead of guessing.
        if (!State.DepthEnable && State.DepthWriteEnable)
        {
            ThrowErrorMessage("GraphicsPipelineStateDesc: DepthStencilState.DepthWriteEnable requires DepthEnable");
        }

        if (State.StencilEnable && !hasDepthAttachment)
        {
            ThrowErrorMessage("GraphicsPipelineStateDesc: DepthStencilState.StencilEnable is true but DepthStencilFormat is Unknown; "
                              "declare a depth-stencil format or set StencilEnable to false");
        }

        if (State.StencilEnable && !IsStencilFormat(Desc.DepthStencilFormat))
        {
            ThrowErrorMessage("GraphicsPipelineStateDesc: StencilEnable requires a format with a stencil component "
                              "(D24_UNORM_S8_UINT or D32_FLOAT_S8X24_UINT)");
        }
    }

    /**
     * @brief
     */
    struct ComputePipelineStateDesc
    {
        RHIRootSignature* pRootSignature = nullptr;
        RHIComputeShader* pComputeShader = nullptr;
    };

    /**
     * @brief
     */
    enum class PipelineStateType
    {
        Graphics,
        Compute,

        Unknown,
    };

    class RHI_API RHIPipelineState
    {
    public:
        /**
         * @brief
         */
        RHIPipelineState();
        /**
         * @brief
         */
        virtual ~RHIPipelineState();
        /**
         * @brief
         * @param device
         * @param desc
         * @return
         */
        virtual bool Initialize(Device* device, const GraphicsPipelineStateDesc& desc) = 0;
        /**
         * @brief
         * @param device
         * @param desc
         * @return
         */
        virtual bool Initialize(Device* device, const ComputePipelineStateDesc& desc) = 0;
        /**
         * @brief
         */
        virtual void Shutdown() = 0;

        /**
         * @brief
         * @return
         */
        virtual bool IsValid() const = 0;
        /**
         * @brief
         * @return
         */
        virtual PipelineStateType GetType() const = 0;
    };
}
