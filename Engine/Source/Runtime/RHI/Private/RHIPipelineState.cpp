#include "RHIPipelineState.h"
#include <string>

namespace RHI
{
    RHIPipelineState::RHIPipelineState() = default;
    RHIPipelineState::~RHIPipelineState() = default;

    void ValidateDepthStencilState(const GraphicsPipelineStateDesc& Desc)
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

    void ValidateGraphicsPipelineAttachmentFormats(const GraphicsPipelineStateDesc& Desc)
    {
        if (Desc.NumRenderTargets > MAX_RENDER_TARGETS)
        {
            ThrowErrorMessage("GraphicsPipelineStateDesc: NumRenderTargets exceeds MAX_RENDER_TARGETS");
        }

        for (uint32_t i = 0; i < Desc.NumRenderTargets; ++i)
        {
            const RHITextureFormat Format = Desc.RenderTargetFormats[i];
            if (Format == RHITextureFormat::Unknown)
            {
                ThrowErrorMessage("GraphicsPipelineStateDesc: RenderTargetFormats[" + std::to_string(i) + "] is Unknown");
            }
            if (IsDepthFormat(Format))
            {
                ThrowErrorMessage("GraphicsPipelineStateDesc: RenderTargetFormats[" + std::to_string(i) + "] is a depth format");
            }
            if (IsCompressedFormat(Format))
            {
                ThrowErrorMessage("GraphicsPipelineStateDesc: RenderTargetFormats[" + std::to_string(i) + "] is a compressed format");
            }
            if (Format == RHITextureFormat::R8G8B8A8_TYPELESS ||
                Format == RHITextureFormat::R16G16B16A16_TYPELESS ||
                Format == RHITextureFormat::R32G32B32A32_TYPELESS ||
                Format == RHITextureFormat::R32_TYPELESS)
            {
                ThrowErrorMessage("GraphicsPipelineStateDesc: RenderTargetFormats[" + std::to_string(i) + "] is a typeless format");
            }
        }
    }

    void RHIPipelineState::SetGraphicsAttachmentFormats(const GraphicsPipelineStateDesc& Desc)
    {
        m_NumRenderTargets = Desc.NumRenderTargets <= MAX_RENDER_TARGETS ? Desc.NumRenderTargets : MAX_RENDER_TARGETS;
        for (uint32_t i = 0; i < MAX_RENDER_TARGETS; ++i)
        {
            m_RenderTargetFormats[i] = i < m_NumRenderTargets ? Desc.RenderTargetFormats[i] : RHITextureFormat::Unknown;
        }
        m_DepthStencilFormat = Desc.DepthStencilFormat;
    }

    void ValidateBoundPipelineAttachments(
        const RHIPipelineState& PipelineState,
        uint32_t NumBoundColorAttachments,
        const RHITextureFormat* BoundColorFormats,
        RHITextureFormat BoundDepthStencilFormat)
    {
        if (PipelineState.GetNumRenderTargets() != NumBoundColorAttachments)
        {
            ThrowErrorMessage("SetPipelineState: PSO declares " +
                std::to_string(PipelineState.GetNumRenderTargets()) + " render target(s) but the rendering scope binds " +
                std::to_string(NumBoundColorAttachments));
        }

        for (uint32_t i = 0; i < NumBoundColorAttachments; ++i)
        {
            const RHITextureFormat PSOFormat = PipelineState.GetRenderTargetFormat(i);
            const RHITextureFormat BoundFormat = BoundColorFormats ? BoundColorFormats[i] : RHITextureFormat::Unknown;
            if (PSOFormat != BoundFormat)
            {
                ThrowErrorMessage("SetPipelineState: PSO RenderTargetFormats[" + std::to_string(i) +
                    "] does not match the bound render target view");
            }
        }

        if (PipelineState.GetDepthStencilFormat() != BoundDepthStencilFormat)
        {
            ThrowErrorMessage("SetPipelineState: PSO DepthStencilFormat does not match the bound depth-stencil view");
        }
    }
}
