#include <Common/Checker.h>
#include "DeviceVulkan.h"
#include "RootSignatureVulkan.h"

#include <string>
#include <utility>
#include <vector>

namespace RHI
{
    namespace
    {
        // ShaderVisibility -> Vulkan shader stage flags; None has no valid stage flags and returns 0.
        VkShaderStageFlags ToVkStageFlags(ShaderVisibility visibility)
        {
            switch (visibility)
            {
            case ShaderVisibility::All:           return VK_SHADER_STAGE_ALL;
            case ShaderVisibility::Vertex:        return VK_SHADER_STAGE_VERTEX_BIT;
            case ShaderVisibility::Hull:          return VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;
            case ShaderVisibility::Domain:        return VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;
            case ShaderVisibility::Geometry:      return VK_SHADER_STAGE_GEOMETRY_BIT;
            case ShaderVisibility::Pixel:         return VK_SHADER_STAGE_FRAGMENT_BIT;
            case ShaderVisibility::Amplification: return VK_SHADER_STAGE_TASK_BIT_NV;
            case ShaderVisibility::Mesh:          return VK_SHADER_STAGE_MESH_BIT_NV;
            case ShaderVisibility::Compute:       return VK_SHADER_STAGE_COMPUTE_BIT;
            default:                              return 0;
            }
        }
    }

    std::shared_ptr<RHIRootSignature> DeviceVulkan::CreateRootSignature(
        const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo)
    {
        auto rootSignature = std::make_shared<RHIRootSignatureVulkan>();
        if (!rootSignature->Initialize(this, desc, pTemplateInfo))
        {
            return nullptr;
        }
        return rootSignature;
    }

    void DeviceVulkan::DeleteRootSignature(std::shared_ptr<RHIRootSignature>& rootSignature)
    {
        if (rootSignature)
        {
            rootSignature->Shutdown();
            rootSignature.reset();
        }
    }

    RHIRootSignatureVulkan::~RHIRootSignatureVulkan()
    {
        Shutdown();
    }

    bool RHIRootSignatureVulkan::Initialize(
        Device* device, const RootSignatureDesc& desc, const RHIRootSignatureTemplateInfo* pTemplateInfo)
    {
        DeviceVulkan* vkDevice = SafeCast<DeviceVulkan>(device);
        if (!vkDevice || !vkDevice->GetDevice() || *vkDevice->GetDevice() == VK_NULL_HANDLE)
        {
            return false;
        }

        // A root signature cannot be initialized twice; callers must explicitly call Shutdown before rebuilding.
        if (m_Device != nullptr || m_PipelineLayout != VK_NULL_HANDLE)
        {
            ThrowErrorMessage("RHIRootSignatureVulkan::Initialize: root signature is already initialized");
        }

        const VkDevice deviceHandle = *vkDevice->GetDevice();

        const RHIRootSignatureTemplateInfoVulkan* pVulkanTemplateInfo = nullptr;
        if (pTemplateInfo != nullptr)
        {
            pVulkanTemplateInfo = SafeCast<const RHIRootSignatureTemplateInfoVulkan>(pTemplateInfo);
            if (pVulkanTemplateInfo == nullptr)
            {
                ThrowErrorMessage("RHIRootSignatureVulkan::Initialize: template info is not a Vulkan root signature template");
            }
        }

        RHIRootSignatureQuotaCounts quotaCounts{};
        std::string quotaError;
        const RHIRootSignatureQuotaCounts* pTemplateQuotaCounts =
            pVulkanTemplateInfo != nullptr ? &pVulkanTemplateInfo->QuotaCounts : nullptr;
        if (!ResolveRootSignatureDescriptorQuota(desc, pTemplateQuotaCounts, quotaCounts, quotaError))
        {
            ThrowErrorMessage("RHIRootSignatureVulkan::Initialize: " + quotaError);
        }

        VkPhysicalDeviceProperties deviceProperties{};
        vkGetPhysicalDeviceProperties(*vkDevice->GetPhysicalDevice(), &deviceProperties);
        const uint32_t maxPushConstantBytes = deviceProperties.limits.maxPushConstantsSize;

        std::vector<RootParameterSlotVK> paramSlots(desc.Parameters.size());

        std::vector<VkPushConstantRange> pushConstantRanges;
        pushConstantRanges.reserve(desc.Parameters.size());
        uint32_t nextPushConstantOffset = 0;

        auto fail = [](const std::string& message) -> void
        {
            ThrowErrorMessage(message);
        };

        for (uint32_t parameterIndex = 0; parameterIndex < static_cast<uint32_t>(desc.Parameters.size()); ++parameterIndex)
        {
            const RootParameterDesc& parameterDesc = desc.Parameters[parameterIndex];
            RootParameterSlotVK& slot = paramSlots[parameterIndex];
            const std::string parameterName = "Root parameter " + std::to_string(parameterIndex);

            if (parameterDesc.Constants.Num32BitValues == 0)
            {
                fail(parameterName + ": constants Num32BitValues must be greater than zero");
            }

            const VkShaderStageFlags stageFlags = ToVkStageFlags(parameterDesc.Visibility);
            if (stageFlags == 0)
            {
                fail(parameterName + ": constants has an unsupported shader visibility");
            }

            const uint64_t rangeSizeBytes = static_cast<uint64_t>(parameterDesc.Constants.Num32BitValues) * sizeof(uint32_t);
            if (rangeSizeBytes > maxPushConstantBytes)
            {
                fail(parameterName + ": constants exceed device maxPushConstantsSize");
            }

            // Each root constants parameter occupies a contiguous, non-overlapping push constant range.
            const uint64_t endOffset = static_cast<uint64_t>(nextPushConstantOffset) + rangeSizeBytes;
            if (endOffset > maxPushConstantBytes)
            {
                fail("Root signature push constants exceed device maxPushConstantsSize");
            }

            VkPushConstantRange range{};
            range.stageFlags = stageFlags;
            range.offset = nextPushConstantOffset;
            range.size = static_cast<uint32_t>(rangeSizeBytes);
            pushConstantRanges.push_back(range);

            slot.PushRangeIndex = static_cast<uint32_t>(pushConstantRanges.size() - 1);
            slot.PushConstantCount32 = parameterDesc.Constants.Num32BitValues;

            nextPushConstantOffset = static_cast<uint32_t>(endOffset);
        }

        // Descriptor tables use the physical VkDescriptorSetLayout from the template info to create the pipeline layout;
        // the logical root signature quota only constrains shader binding declarations and access ranges, so no second set layout is created here.
        VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
        if (pVulkanTemplateInfo != nullptr)
        {
            if (pVulkanTemplateInfo->SetLayout == VK_NULL_HANDLE)
            {
                fail("RHIRootSignatureVulkan::Initialize: template info has no valid VkDescriptorSetLayout");
            }
            descriptorSetLayout = pVulkanTemplateInfo->SetLayout;
        }

        VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
        pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pipelineLayoutInfo.setLayoutCount = descriptorSetLayout != VK_NULL_HANDLE ? 1u : 0u;
        pipelineLayoutInfo.pSetLayouts = descriptorSetLayout != VK_NULL_HANDLE ? &descriptorSetLayout : nullptr;
        pipelineLayoutInfo.pushConstantRangeCount = static_cast<uint32_t>(pushConstantRanges.size());
        pipelineLayoutInfo.pPushConstantRanges = pushConstantRanges.empty() ? nullptr : pushConstantRanges.data();

        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        const VkResult createResult = vkCreatePipelineLayout(deviceHandle, &pipelineLayoutInfo, nullptr, &pipelineLayout);
        if (createResult != VK_SUCCESS)
        {
            fail("RHIRootSignatureVulkan::Initialize: failed to create VkPipelineLayout");
        }

        m_Device = vkDevice->GetDevice();
        m_PipelineLayout = pipelineLayout;
        m_ParamSlots = std::move(paramSlots);
        m_PushConstantRanges = std::move(pushConstantRanges);
        m_DescriptorQuotaCounts = quotaCounts;
        return true;
    }

    void RHIRootSignatureVulkan::Shutdown()
    {
        const VkDevice deviceHandle = GetDevice();
        if (deviceHandle != VK_NULL_HANDLE && m_PipelineLayout != VK_NULL_HANDLE)
        {
            vkDestroyPipelineLayout(deviceHandle, m_PipelineLayout, nullptr);
            m_PipelineLayout = VK_NULL_HANDLE;
        }

        m_ParamSlots.clear();
        m_PushConstantRanges.clear();
        m_DescriptorQuotaCounts.fill(0u);
        m_Device = nullptr;
    }

    bool RHIRootSignatureVulkan::IsValid() const
    {
        return GetDevice() != VK_NULL_HANDLE && m_PipelineLayout != VK_NULL_HANDLE;
    }
}
