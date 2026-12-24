
#include "RHID3D12.h"
#include "RHIResourceD3D12.h"
#include "RHIPipelineStateD3D12.h"
#include "RHIRootSignatureD3D12.h"
#include "RHIFormatD3D12.h"

namespace RHI
{
    namespace
    {
        D3D12_INPUT_CLASSIFICATION ConvertInputClassification(InputClassification classification)
        {
            switch (classification)
            {
            case InputClassification::PerVertexData:
                return D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
            case InputClassification::PerInstanceData:
                return D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA;
            default:
                return D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
            }
        }
        
        D3D12_FILL_MODE ConvertFillMode(RHIFillMode fillMode)
        {
            switch (fillMode)
            {
            case RHIFillMode::Wireframe: return D3D12_FILL_MODE_WIREFRAME;
            case RHIFillMode::Solid:     return D3D12_FILL_MODE_SOLID;
            default:                     return D3D12_FILL_MODE_SOLID;
            }
        }

        D3D12_CULL_MODE ConvertCullMode(RHICullMode cullMode)
        {
            switch (cullMode)
            {
            case RHICullMode::None:  return D3D12_CULL_MODE_NONE;
            case RHICullMode::Front: return D3D12_CULL_MODE_FRONT;
            case RHICullMode::Back:  return D3D12_CULL_MODE_BACK;
            default:                 return D3D12_CULL_MODE_BACK;
            }
        }

        // RHICompareFunc orders its values exactly like D3D12_COMPARISON_FUNC (NEVER = 1 ... ALWAYS = 8).
        D3D12_COMPARISON_FUNC ConvertComparisonFunc(RHICompareFunc func)
        {
            switch (func)
            {
            case RHICompareFunc::Never:        return D3D12_COMPARISON_FUNC_NEVER;
            case RHICompareFunc::Less:         return D3D12_COMPARISON_FUNC_LESS;
            case RHICompareFunc::Equal:        return D3D12_COMPARISON_FUNC_EQUAL;
            case RHICompareFunc::LessEqual:    return D3D12_COMPARISON_FUNC_LESS_EQUAL;
            case RHICompareFunc::Greater:      return D3D12_COMPARISON_FUNC_GREATER;
            case RHICompareFunc::NotEqual:     return D3D12_COMPARISON_FUNC_NOT_EQUAL;
            case RHICompareFunc::GreaterEqual: return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
            case RHICompareFunc::Always:       return D3D12_COMPARISON_FUNC_ALWAYS;
            default:                           return D3D12_COMPARISON_FUNC_ALWAYS;
            }
        }

        D3D12_STENCIL_OP ConvertStencilOp(RHIStencilOp op)
        {
            switch (op)
            {
            case RHIStencilOp::Keep:              return D3D12_STENCIL_OP_KEEP;
            case RHIStencilOp::Zero:              return D3D12_STENCIL_OP_ZERO;
            case RHIStencilOp::Replace:           return D3D12_STENCIL_OP_REPLACE;
            case RHIStencilOp::IncrementSaturate: return D3D12_STENCIL_OP_INCR_SAT;
            case RHIStencilOp::DecrementSaturate: return D3D12_STENCIL_OP_DECR_SAT;
            case RHIStencilOp::Invert:            return D3D12_STENCIL_OP_INVERT;
            case RHIStencilOp::Increment:         return D3D12_STENCIL_OP_INCR;
            case RHIStencilOp::Decrement:         return D3D12_STENCIL_OP_DECR;
            default:                              return D3D12_STENCIL_OP_KEEP;
            }
        }

        D3D12_BLEND ConvertBlendFactor(RHIBlendFactor factor)
        {
            switch (factor)
            {
            case RHIBlendFactor::Zero:             return D3D12_BLEND_ZERO;
            case RHIBlendFactor::One:              return D3D12_BLEND_ONE;
            case RHIBlendFactor::SrcColor:         return D3D12_BLEND_SRC_COLOR;
            case RHIBlendFactor::InvSrcColor:      return D3D12_BLEND_INV_SRC_COLOR;
            case RHIBlendFactor::SrcAlpha:         return D3D12_BLEND_SRC_ALPHA;
            case RHIBlendFactor::InvSrcAlpha:      return D3D12_BLEND_INV_SRC_ALPHA;
            case RHIBlendFactor::DestAlpha:        return D3D12_BLEND_DEST_ALPHA;
            case RHIBlendFactor::InvDestAlpha:     return D3D12_BLEND_INV_DEST_ALPHA;
            case RHIBlendFactor::DestColor:        return D3D12_BLEND_DEST_COLOR;
            case RHIBlendFactor::InvDestColor:     return D3D12_BLEND_INV_DEST_COLOR;
            case RHIBlendFactor::SrcAlphaSaturate: return D3D12_BLEND_SRC_ALPHA_SAT;
            case RHIBlendFactor::BlendFactor:      return D3D12_BLEND_BLEND_FACTOR;
            case RHIBlendFactor::InvBlendFactor:   return D3D12_BLEND_INV_BLEND_FACTOR;
            case RHIBlendFactor::Src1Color:        return D3D12_BLEND_SRC1_COLOR;
            case RHIBlendFactor::InvSrc1Color:     return D3D12_BLEND_INV_SRC1_COLOR;
            case RHIBlendFactor::Src1Alpha:        return D3D12_BLEND_SRC1_ALPHA;
            case RHIBlendFactor::InvSrc1Alpha:     return D3D12_BLEND_INV_SRC1_ALPHA;
            default:                               return D3D12_BLEND_ONE;
            }
        }

        D3D12_BLEND_OP ConvertBlendOp(RHIBlendOp op)
        {
            switch (op)
            {
            case RHIBlendOp::Add:             return D3D12_BLEND_OP_ADD;
            case RHIBlendOp::Subtract:        return D3D12_BLEND_OP_SUBTRACT;
            case RHIBlendOp::ReverseSubtract: return D3D12_BLEND_OP_REV_SUBTRACT;
            case RHIBlendOp::Min:             return D3D12_BLEND_OP_MIN;
            case RHIBlendOp::Max:             return D3D12_BLEND_OP_MAX;
            default:                          return D3D12_BLEND_OP_ADD;
            }
        }

        D3D12_RENDER_TARGET_BLEND_DESC ConvertRenderTargetBlend(const RenderTargetBlendDesc& desc)
        {
            D3D12_RENDER_TARGET_BLEND_DESC d3dDesc{};
            d3dDesc.BlendEnable           = desc.BlendEnable;
            d3dDesc.LogicOpEnable         = FALSE;   // RHI has no logic op yet
            d3dDesc.LogicOp               = D3D12_LOGIC_OP_NOOP;
            d3dDesc.SrcBlend              = ConvertBlendFactor(desc.SrcColorBlendFactor);
            d3dDesc.DestBlend             = ConvertBlendFactor(desc.DestColorBlendFactor);
            d3dDesc.BlendOp               = ConvertBlendOp(desc.ColorBlendOp);
            d3dDesc.SrcBlendAlpha         = ConvertBlendFactor(desc.SrcAlphaBlendFactor);
            d3dDesc.DestBlendAlpha        = ConvertBlendFactor(desc.DestAlphaBlendFactor);
            d3dDesc.BlendOpAlpha          = ConvertBlendOp(desc.AlphaBlendOp);
            // RHIColorWriteMask uses the same bit layout as D3D12_COLOR_WRITE_ENABLE
            d3dDesc.RenderTargetWriteMask = static_cast<UINT8>(desc.ColorWriteMask);
            return d3dDesc;
        }

        D3D12_BLEND_DESC ConvertBlendState(const BlendStateDesc& blendState)
        {
            D3D12_BLEND_DESC desc{};
            desc.AlphaToCoverageEnable  = blendState.AlphaToCoverageEnable;
            desc.IndependentBlendEnable = blendState.IndependentBlendEnable;
            for (UINT i = 0; i < D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
                desc.RenderTarget[i] = ConvertRenderTargetBlend(blendState.RenderTarget[i]);
            return desc;
        }

        D3D12_RASTERIZER_DESC ConvertRasterizerState(const RasterizerStateDesc& rasterizerState)
        {
            D3D12_RASTERIZER_DESC desc{};
            desc.FillMode              = ConvertFillMode(rasterizerState.FillMode);
            desc.CullMode              = ConvertCullMode(rasterizerState.CullMode);
            desc.FrontCounterClockwise = rasterizerState.FrontCounterClockwise;
            desc.DepthBias             = rasterizerState.DepthBias;
            desc.DepthBiasClamp        = rasterizerState.DepthBiasClamp;
            desc.SlopeScaledDepthBias  = rasterizerState.SlopeScaledDepthBias;
            desc.DepthClipEnable       = rasterizerState.DepthClipEnable;
            // Line anti-aliasing and scissor toggles are not exposed by the RHI: D3D12 has no
            // ScissorEnable / LineWidth, and its MultisampleEnable / AntialiasedLineEnable only
            // select a line rasterization algorithm, which Vulkan cannot mirror without an extension.
            desc.MultisampleEnable     = FALSE;
            desc.AntialiasedLineEnable = FALSE;
            desc.ForcedSampleCount     = 0;
            desc.ConservativeRaster    = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
            return desc;
        }

        D3D12_DEPTH_STENCIL_DESC ConvertDepthStencilState(const DepthStencilStateDesc& depthStencilState)
        {
            D3D12_DEPTH_STENCIL_DESC desc{};
            desc.DepthEnable      = depthStencilState.DepthEnable;
            desc.DepthWriteMask   = depthStencilState.DepthWriteEnable ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
            desc.DepthFunc        = ConvertComparisonFunc(depthStencilState.DepthFunc);
            desc.StencilEnable    = depthStencilState.StencilEnable;
            desc.StencilReadMask  = depthStencilState.StencilReadMask;
            desc.StencilWriteMask = depthStencilState.StencilWriteMask;

            desc.FrontFace.StencilFailOp      = ConvertStencilOp(depthStencilState.FrontFace.StencilFailOp);
            desc.FrontFace.StencilDepthFailOp = ConvertStencilOp(depthStencilState.FrontFace.StencilDepthFailOp);
            desc.FrontFace.StencilPassOp      = ConvertStencilOp(depthStencilState.FrontFace.StencilPassOp);
            desc.FrontFace.StencilFunc        = ConvertComparisonFunc(depthStencilState.FrontFace.StencilFunc);
            desc.BackFace = desc.FrontFace;

            desc.BackFace.StencilFailOp      = ConvertStencilOp(depthStencilState.BackFace.StencilFailOp);
            desc.BackFace.StencilDepthFailOp = ConvertStencilOp(depthStencilState.BackFace.StencilDepthFailOp);
            desc.BackFace.StencilPassOp      = ConvertStencilOp(depthStencilState.BackFace.StencilPassOp);
            desc.BackFace.StencilFunc        = ConvertComparisonFunc(depthStencilState.BackFace.StencilFunc);
            return desc;
        }

        D3D12_INPUT_ELEMENT_DESC ConvertInputLayout(const InputElementDesc& desc)
        {
            D3D12_INPUT_ELEMENT_DESC d3dDesc = {};
            d3dDesc.SemanticName = desc.SemanticName;
            d3dDesc.SemanticIndex = desc.SemanticIndex;
            d3dDesc.Format = ToDXGIFormat(desc.Format);
            d3dDesc.InputSlot = desc.InputSlot;
            d3dDesc.AlignedByteOffset = desc.AlignedByteOffset;
            d3dDesc.InputSlotClass = ConvertInputClassification(desc.InputSlotClass);
            d3dDesc.InstanceDataStepRate = desc.InstanceDataStepRate;
            return d3dDesc;
        }
    }

    RHIPipelineStateD3D12::RHIPipelineStateD3D12()
    {
    }

    RHIPipelineStateD3D12::~RHIPipelineStateD3D12()
    {
        Shutdown();
    }

    bool RHIPipelineStateD3D12::Initialize(Device* device, const GraphicsPipelineStateDesc& desc)
    {
        // Reject contradictory fixed-function state before creating any D3D12 object.
        ValidateDepthStencilState(desc);
        ValidateGraphicsPipelineAttachmentFormats(desc);

        // check params
        if (!device || !desc.pRootSignature || !desc.pVertexShader || !desc.pPixelShader)
        {
            ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: Device, RootSignature, VertexShader, or PixelShader is null");
            return false;
        }

        // check d3d12 device
        auto dx12Device = SafeCast<DeviceD3D12>(device);
        auto d3dDevice = dx12Device->GetDevice();
        if (!d3dDevice)
        {
            ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: Device is null");
            return false;
        }

        // check root signature
        auto rootSig = SafeCast<RHIRootSignatureD3D12>(desc.pRootSignature);
        if (!rootSig->GetRootSignature())
        {
            ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: RootSignature is not a RHIRootSignatureD3D12");
            return false;
        }

        // check vertex and pixel shader
        auto vsShader = SafeCast<VertexShaderD3D12>(desc.pVertexShader);
        auto psShader = SafeCast<PixelShaderD3D12>(desc.pPixelShader);
        if (!vsShader || !psShader)
        {
            ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: VertexShader or PixelShader is not a VertexShaderD3D12 or PixelShaderD3D12");
            return false;
        }
        
        // convert input layout
        std::vector<D3D12_INPUT_ELEMENT_DESC> d3d12Elements;
        d3d12Elements.reserve(desc.NumInputElements); 
        for (int i = 0; i < desc.NumInputElements; i++)
        {
            auto& inputElement = desc.pInputElementDesc[i];
            d3d12Elements.push_back(RHI::ConvertInputLayout(inputElement ));
        }

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = rootSig->GetRootSignature();
        psoDesc.InputLayout = {d3d12Elements.data(),static_cast<UINT>(d3d12Elements.size()) };
        psoDesc.VS = CD3DX12_SHADER_BYTECODE(vsShader->GetBytecode().data(), static_cast<UINT>(vsShader->GetBytecode().size()));
        psoDesc.PS = CD3DX12_SHADER_BYTECODE(psShader->GetBytecode().data(), static_cast<UINT>(psShader->GetBytecode().size()));

        if (desc.pGeometryShader)
        {
            auto gsShader = SafeCast<GeometryShaderD3D12>(desc.pGeometryShader);
            psoDesc.GS = CD3DX12_SHADER_BYTECODE(gsShader->GetBytecode().data(), static_cast<UINT>(gsShader->GetBytecode().size()));
        }

        if (desc.pHullShader)
        {
            auto hsShader = SafeCast<HullShaderD3D12>(desc.pHullShader);
            psoDesc.HS = CD3DX12_SHADER_BYTECODE(hsShader->GetBytecode().data(), static_cast<UINT>(hsShader->GetBytecode().size()));
        }

        if (desc.pDomainShader)
        {
            auto dsShader = SafeCast<DomainShaderD3D12>(desc.pDomainShader);
            psoDesc.DS = CD3DX12_SHADER_BYTECODE(dsShader->GetBytecode().data(), static_cast<UINT>(dsShader->GetBytecode().size()));
        }

        psoDesc.BlendState = ConvertBlendState(desc.BlendState);
        psoDesc.SampleMask = UINT_MAX;
        psoDesc.RasterizerState = ConvertRasterizerState(desc.RasterizerState);
        psoDesc.DepthStencilState = ConvertDepthStencilState(desc.DepthStencilState);
        psoDesc.DSVFormat = ToDXGIFormat(desc.DepthStencilFormat);

        psoDesc.NumRenderTargets = desc.NumRenderTargets;
        for (UINT i = 0; i < desc.NumRenderTargets; ++i)
        {
            psoDesc.RTVFormats[i] = ToDXGIFormat(desc.RenderTargetFormats[i]);
            if (psoDesc.RTVFormats[i] == DXGI_FORMAT_UNKNOWN)
            {
                ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: render target " + std::to_string(i)
                    + " has no D3D12 format equivalent");
                return false;
            }
        }
        if (desc.DepthStencilFormat != RHITextureFormat::Unknown)
        {
            if (psoDesc.DSVFormat == DXGI_FORMAT_UNKNOWN)
            {
                ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: DepthStencilFormat has no D3D12 format equivalent");
                return false;
            }
        }

        // TODO: Primitive topology type data initialization
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.SampleDesc.Quality = 0;
        psoDesc.NodeMask = 0;

        HRESULT hr = d3dDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_pPipelineState));
        if (FAILED(hr))
            return false;

        SetGraphicsAttachmentFormats(desc);
        Type = PipelineStateType::Graphics;
        return true;
    }

    bool RHIPipelineStateD3D12::Initialize(Device* device, const ComputePipelineStateDesc& desc)
    {
        // check params
        if (!device || !desc.pRootSignature || !desc.pComputeShader)
            return false;

        // check d3d12 device
        auto dx12Device = SafeCast<DeviceD3D12>(device);
        auto d3dDevice = dx12Device->GetDevice();
        if (!d3dDevice)
        {
            ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: Device is null");
            return false;
        }

        // check root signature
        auto rootSig = SafeCast<RHIRootSignatureD3D12>(desc.pRootSignature);
        if (!rootSig->GetRootSignature())
        {
            ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: RootSignature is not a RHIRootSignatureD3D12");
            return false;
        }

        // check compute shader
        auto csShader = SafeCast<ComputeShaderD3D12>(desc.pComputeShader);
        if (!csShader)
        {
            ThrowErrorMessage("RHIPipelineStateD3D12::Initialize: ComputeShader is not a ComputeShaderD3D12");
            return false;
        }

        D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = rootSig->GetRootSignature();
        psoDesc.CS.pShaderBytecode = csShader->GetBytecode().data();
        psoDesc.CS.BytecodeLength = static_cast<UINT>(csShader->GetBytecode().size());
        psoDesc.NodeMask = 0;

        ThrowIfFailed(d3dDevice->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&m_pPipelineState)));

        Type = PipelineStateType::Compute;
        return true;
    }

    void RHIPipelineStateD3D12::Shutdown()
    {
        m_pPipelineState.Reset();
    }

    bool RHIPipelineStateD3D12::IsValid() const
    {
        return m_pPipelineState != nullptr;
    }

    PipelineStateType RHIPipelineStateD3D12::GetType() const
    {
        return Type;
    }

    // ============== DeviceD3D12 ==============
    std::shared_ptr<RHIPipelineState> DeviceD3D12::CreateGraphicsPipelineState(const GraphicsPipelineStateDesc& desc)
    {
        auto pipelineState = std::make_shared<RHIPipelineStateD3D12>();
        if (pipelineState->Initialize(this, desc))
        {
            return pipelineState;
        }
        return nullptr;
    }

    std::shared_ptr<RHIPipelineState> DeviceD3D12::CreateComputePipelineState(const ComputePipelineStateDesc& desc)
    {
        auto pipelineState = std::make_shared<RHIPipelineStateD3D12>();
        if (pipelineState->Initialize(this, desc))
        {
            return pipelineState;
        }
        return nullptr;
    }

    void DeviceD3D12::DeletePipelineState(std::shared_ptr<RHIPipelineState>& pipelineState)
    {
        if (pipelineState)
        {
            auto dx12PipelineState = SafeCast<RHIPipelineStateD3D12>(pipelineState.get());
            if (dx12PipelineState)
            {
                dx12PipelineState->Shutdown();
            }
            pipelineState.reset();
        }
    }
}
