#pragma once

#include "Common/RHI_API.h"
#include "RHIDescriptorHeap.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace RHI
{
    class Device;

    // Common base class for root signature creation template info: it holds no common fields;
    // each backend derives its own concrete type.
    class RHI_API RHIRootSignatureTemplateInfo
    {
    public:
        virtual ~RHIRootSignatureTemplateInfo() = default;
    };

    // Shader stages that can see a root parameter; None is only an unset sentinel and must be replaced on creation.
    enum class ShaderVisibility : uint8_t
    {
        None = 0,
        All = 1,
        Vertex = 2,
        Hull = 3,
        Domain = 4,
        Geometry = 5,
        Pixel = 6,
        Amplification = 7,
        Mesh = 8,
        Compute = 9,
    };

    // Root constants description; Num32BitValues is the number of 32-bit values occupied.
    struct RootConstantsDesc
    {
        uint32_t Num32BitValues = 0u;
    };

    // Description of one explicit root parameter. Descriptor tables are generated automatically
    // from RootSignatureDesc::DescriptorQuota; Parameters only holds root constants.
    struct RootParameterDesc
    {
        ShaderVisibility Visibility = ShaderVisibility::All;
        RootConstantsDesc Constants{};
    };

    // Root signature description. DescriptorQuota uses the same quota structure as a descriptor heap.
    // Parameters form the explicit root parameters first; generated descriptor tables follow them.
    struct RootSignatureDesc
    {
        DescriptorPoolCreateInfo DescriptorQuota{};
        std::vector<RootParameterDesc> Parameters;
    };

    using RHIRootSignatureQuotaCounts =
        std::array<uint32_t, static_cast<size_t>(RHIDescriptorQuotaType::Count)>;

    // Resolves the logical root signature quota into per-type counts and validates it:
    // - quota types are valid and unique;
    // - counts do not exceed RHI hard limits;
    // - each type does not exceed the template quota (template quota is required for non-zero quotas).
    RHI_API bool ResolveRootSignatureDescriptorQuota(
        const RootSignatureDesc& desc,
        const RHIRootSignatureQuotaCounts* pTemplateQuotaCounts,
        RHIRootSignatureQuotaCounts& outQuotaCounts,
        std::string& outError);

    // Common root signature interface; each backend creates its native root signature object.
    class RHI_API RHIRootSignature
    {
    public:
        RHIRootSignature();
        virtual ~RHIRootSignature();

        // Creates the native root signature from the device, description, and template info;
        // template info may be null when no descriptor quota is declared; returns false on failure.
        virtual bool Initialize(Device* device, const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo) = 0;

        // Releases native root signature resources; safe to call repeatedly.
        virtual void Shutdown() = 0;

        // Whether the native root signature was created successfully.
        virtual bool IsValid() const = 0;
    };
}
