#pragma once

#include <RHIRootSignature.h>
#include <array>
#include <d3d12.h>
#include <wrl/client.h>

namespace RHI
{
    // D3D12 root signature template info: only needs the descriptor heap's per-type quota counts.
    struct RHIRootSignatureTemplateInfoD3D12 final : RHIRootSignatureTemplateInfo
    {
        // Physical capacity of each descriptor quota type in the heap, indexed by RHIDescriptorQuotaType.
        RHIRootSignatureQuotaCounts QuotaCounts{};
    };

    // D3D12 root signature object that directly owns ID3D12RootSignature.
    class RHIRootSignatureD3D12 final : public RHIRootSignature
    {
    public:
        RHIRootSignatureD3D12() = default;
        ~RHIRootSignatureD3D12() override;

        bool Initialize(Device* device, const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo) override;
        void Shutdown() override;
        bool IsValid() const override;

        ID3D12RootSignature* GetRootSignature() const { return m_RootSignature.Get(); }

        // Returns the root parameter index of the descriptor table generated from the root signature quota,
        // or UINT32_MAX when that quota type is not declared.
        uint32_t GetDescriptorTableRootParameterIndex(RHIDescriptorQuotaType quotaType) const
        {
            const uint32_t typeIndex = static_cast<uint32_t>(quotaType);
            if (typeIndex >= m_DescriptorTableRootParameterIndices.size())
            {
                return UINT32_MAX;
            }
            return m_DescriptorTableRootParameterIndices[typeIndex];
        }

    private:
        Microsoft::WRL::ComPtr<ID3D12RootSignature> m_RootSignature;

        // Descriptor table root parameter index for each quota type; UINT32_MAX when no table was generated.
        std::array<uint32_t, static_cast<size_t>(RHIDescriptorQuotaType::Count)> m_DescriptorTableRootParameterIndices{};
    };
}
