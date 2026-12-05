#pragma once
#include "Common/RHI_API.h"
#include "Common/RHIDefinitions.h"
#include "Common/RHIConfig.h"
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
