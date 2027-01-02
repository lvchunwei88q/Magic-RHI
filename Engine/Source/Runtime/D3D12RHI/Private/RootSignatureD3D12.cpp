#include <Common/Checker.h>
#include "DeviceD3D12.h"
#include "RootSignatureD3D12.h"

#include <string>
#include <vector>

namespace RHI
{
    namespace
    {
        // ShaderVisibility -> D3D12_SHADER_VISIBILITY; None cannot be expressed in a D3D12 root signature and returns false.
        bool TryTranslateVisibility(ShaderVisibility visibility, D3D12_SHADER_VISIBILITY& outVisibility)
        {
            switch (visibility)
            {
            case ShaderVisibility::All:
            case ShaderVisibility::Compute:
                outVisibility = D3D12_SHADER_VISIBILITY_ALL;
                return true;
            case ShaderVisibility::Vertex:
                outVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
                return true;
            case ShaderVisibility::Hull:
                outVisibility = D3D12_SHADER_VISIBILITY_HULL;
                return true;
            case ShaderVisibility::Domain:
                outVisibility = D3D12_SHADER_VISIBILITY_DOMAIN;
                return true;
            case ShaderVisibility::Geometry:
                outVisibility = D3D12_SHADER_VISIBILITY_GEOMETRY;
                return true;
            case ShaderVisibility::Pixel:
                outVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
                return true;
            case ShaderVisibility::Amplification:
                outVisibility = D3D12_SHADER_VISIBILITY_AMPLIFICATION;
                return true;
            case ShaderVisibility::Mesh:
                outVisibility = D3D12_SHADER_VISIBILITY_MESH;
                return true;
            default:
                return false;
            }
        }

        // RHI quota type -> D3D12 descriptor range type.
        bool TryTranslateQuotaType(RHIDescriptorQuotaType quotaType, D3D12_DESCRIPTOR_RANGE_TYPE& outRangeType)
        {
            switch (quotaType)
            {
            case RHIDescriptorQuotaType::UniformBuffer:
                outRangeType = D3D12_DESCRIPTOR_RANGE_TYPE_CBV;
                return true;
            case RHIDescriptorQuotaType::SampledImage:
            case RHIDescriptorQuotaType::StorageBuffer:
            case RHIDescriptorQuotaType::UniformTexelBuffer:
                outRangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
                return true;
            case RHIDescriptorQuotaType::StorageImage:
            case RHIDescriptorQuotaType::StorageTexelBuffer:
                outRangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
                return true;
            case RHIDescriptorQuotaType::Sampler:
                outRangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
                return true;
            default:
                return false;
            }
        }

        // The common root signature does not expose D3D12 shader registers or register spaces.
        // The backend allocates registers sequentially per range type and always uses register space 0.
        struct D3D12BindingCursor
        {
            uint32_t NextCBVRegister = 0;
            uint32_t NextSRVRegister = 0;
            uint32_t NextUAVRegister = 0;
            uint32_t NextSamplerRegister = 0;
        };

        uint32_t AllocateShaderRegister(D3D12BindingCursor& cursor, D3D12_DESCRIPTOR_RANGE_TYPE rangeType, uint32_t count)
        {
            uint32_t* nextRegister = nullptr;
            switch (rangeType)
            {
            case D3D12_DESCRIPTOR_RANGE_TYPE_CBV:
                nextRegister = &cursor.NextCBVRegister;
                break;
            case D3D12_DESCRIPTOR_RANGE_TYPE_SRV:
                nextRegister = &cursor.NextSRVRegister;
                break;
            case D3D12_DESCRIPTOR_RANGE_TYPE_UAV:
                nextRegister = &cursor.NextUAVRegister;
                break;
            case D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER:
                nextRegister = &cursor.NextSamplerRegister;
                break;
            default:
                ThrowErrorMessage("RHIRootSignatureD3D12::Initialize: unsupported D3D12 descriptor range type");
                return 0;
            }

            const uint32_t baseRegister = *nextRegister;
            *nextRegister += count;
            return baseRegister;
        }
    }

    std::shared_ptr<RHIRootSignature> DeviceD3D12::CreateRootSignature(
        const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo)
    {
        auto rootSignature = std::make_shared<RHIRootSignatureD3D12>();
        if (!rootSignature->Initialize(this, desc, pTemplateInfo))
        {
            return nullptr;
        }
        return rootSignature;
    }

    void DeviceD3D12::DeleteRootSignature(std::shared_ptr<RHIRootSignature>& rootSignature)
    {
        if (rootSignature)
        {
            rootSignature->Shutdown();
            rootSignature.reset();
        }
    }

    RHIRootSignatureD3D12::~RHIRootSignatureD3D12()
    {
        Shutdown();
    }

    bool RHIRootSignatureD3D12::Initialize(
        Device* device, const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo)
    {
        DeviceD3D12* dx12Device = SafeCast<DeviceD3D12>(device);
        if (!dx12Device || !dx12Device->GetDevice())
        {
            return false;
        }

        // A root signature cannot be initialized twice; callers must explicitly call Shutdown before rebuilding.
        if (m_RootSignature != nullptr)
        {
            ThrowErrorMessage("RHIRootSignatureD3D12::Initialize: root signature is already initialized");
        }

        const RHIRootSignatureQuotaCounts* pTemplateQuotaCounts = nullptr;
        if (pTemplateInfo != nullptr)
        {
            const RHIRootSignatureTemplateInfoD3D12* pD3D12TemplateInfo =
                SafeCast<const RHIRootSignatureTemplateInfoD3D12>(pTemplateInfo);
            if (pD3D12TemplateInfo == nullptr)
            {
                ThrowErrorMessage("RHIRootSignatureD3D12::Initialize: template info is not a D3D12 root signature template");
            }
            pTemplateQuotaCounts = &pD3D12TemplateInfo->QuotaCounts;
        }

        RHIRootSignatureQuotaCounts quotaCounts{};
        std::string quotaError;
        if (!ResolveRootSignatureDescriptorQuota(desc, pTemplateQuotaCounts, quotaCounts, quotaError))
        {
            ThrowErrorMessage("RHIRootSignatureD3D12::Initialize: " + quotaError);
        }

        // Explicit root parameters come first; generated descriptor tables are appended after them
        // so existing root constant parameter indices remain unchanged.
        constexpr size_t QuotaTypeCount = static_cast<size_t>(RHIDescriptorQuotaType::Count);
        std::vector<D3D12_ROOT_PARAMETER> rootParameters;
        rootParameters.reserve(desc.Parameters.size() + QuotaTypeCount);

        // Each generated descriptor table owns one native range; reserve capacity first so stored pointers stay valid.
        std::vector<D3D12_DESCRIPTOR_RANGE> descriptorRanges;
        descriptorRanges.reserve(QuotaTypeCount);

        D3D12BindingCursor bindingCursor;

        for (uint32_t parameterIndex = 0; parameterIndex < static_cast<uint32_t>(desc.Parameters.size()); ++parameterIndex)
        {
            const RootParameterDesc& parameterDesc = desc.Parameters[parameterIndex];
            const std::string parameterName = "Root parameter " + std::to_string(parameterIndex);

            D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL;
            if (!TryTranslateVisibility(parameterDesc.Visibility, visibility))
            {
                ThrowErrorMessage(parameterName + ": unsupported shader visibility");
            }

            D3D12_ROOT_PARAMETER rootParameter{};
            rootParameter.ShaderVisibility = visibility;

            if (parameterDesc.Constants.Num32BitValues == 0)
            {
                ThrowErrorMessage(parameterName + ": constants Num32BitValues must be greater than zero");
            }

            rootParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
            rootParameter.Constants.ShaderRegister = AllocateShaderRegister(bindingCursor, D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1);
            rootParameter.Constants.RegisterSpace = 0;
            rootParameter.Constants.Num32BitValues = parameterDesc.Constants.Num32BitValues;

            rootParameters.push_back(rootParameter);
        }

        // Generate descriptor tables in fixed quota type order; each table covers the full logical quota for that type.
        m_DescriptorTableRootParameterIndices.fill(UINT32_MAX);
        for (size_t quotaIndex = 0; quotaIndex < QuotaTypeCount; ++quotaIndex)
        {
            const uint32_t quotaCount = quotaCounts[quotaIndex];
            if (quotaCount == 0u)
            {
                continue;
            }

            const RHIDescriptorQuotaType quotaType = static_cast<RHIDescriptorQuotaType>(quotaIndex);
            D3D12_DESCRIPTOR_RANGE_TYPE rangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            if (!TryTranslateQuotaType(quotaType, rangeType))
            {
                ThrowErrorMessage("RHIRootSignatureD3D12::Initialize: unsupported descriptor quota type");
            }

            D3D12_DESCRIPTOR_RANGE range{};
            range.RangeType = rangeType;
            range.NumDescriptors = quotaCount;
            range.BaseShaderRegister = AllocateShaderRegister(bindingCursor, rangeType, quotaCount);
            range.RegisterSpace = 0;
            range.OffsetInDescriptorsFromTableStart = 0;
            descriptorRanges.push_back(range);

            D3D12_ROOT_PARAMETER rootParameter{};
            rootParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            rootParameter.DescriptorTable.NumDescriptorRanges = 1;
            rootParameter.DescriptorTable.pDescriptorRanges = &descriptorRanges.back();
            rootParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

            m_DescriptorTableRootParameterIndices[quotaIndex] = static_cast<uint32_t>(rootParameters.size());
            rootParameters.push_back(rootParameter);
        }

        D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc{};
        rootSignatureDesc.NumParameters = static_cast<UINT>(rootParameters.size());
        rootSignatureDesc.pParameters = rootParameters.empty() ? nullptr : rootParameters.data();
        rootSignatureDesc.NumStaticSamplers = 0;
        rootSignatureDesc.pStaticSamplers = nullptr;
        // The common root signature does not expose D3D12-specific flags; the backend allows input layout by default
        // and leaves the other permissions open.
        rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
        Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
        const HRESULT serializeResult = D3D12SerializeRootSignature(
            &rootSignatureDesc,
            D3D_ROOT_SIGNATURE_VERSION_1_0,
            signatureBlob.GetAddressOf(),
            errorBlob.GetAddressOf());
        if (FAILED(serializeResult))
        {
            const char* errorText = errorBlob
                ? static_cast<const char*>(errorBlob->GetBufferPointer())
                : "unknown serialization error";
            ThrowErrorMessage(std::string("RHIRootSignatureD3D12::Initialize: failed to serialize root signature: ") + errorText);
        }

        const HRESULT createResult = dx12Device->GetDevice()->CreateRootSignature(
            0,
            signatureBlob->GetBufferPointer(),
            signatureBlob->GetBufferSize(),
            IID_PPV_ARGS(m_RootSignature.GetAddressOf()));
        ThrowIfFailed(createResult);

        return true;
    }

    void RHIRootSignatureD3D12::Shutdown()
    {
        m_RootSignature.Reset();
        m_DescriptorTableRootParameterIndices.fill(UINT32_MAX);
    }

    bool RHIRootSignatureD3D12::IsValid() const
    {
        return m_RootSignature != nullptr;
    }
}
