#include "RHIRootSignature.h"

#include <string>

namespace RHI
{
    RHIRootSignature::RHIRootSignature() = default;
    RHIRootSignature::~RHIRootSignature() = default;

    bool ResolveRootSignatureDescriptorQuota(
        const RootSignatureDesc& desc,
        const RHIDescriptorHeap* pDescriptorHeap,
        RHIRootSignatureQuotaCounts& outQuotaCounts,
        std::string& outError)
    {
        outQuotaCounts.fill(0u);
        outError.clear();

        const DescriptorPoolCreateInfo& quota = desc.DescriptorQuota;
        if (quota.PoolSizeCount > 0 && quota.PoolSizes == nullptr)
        {
            outError = "Root signature descriptor quota has a null PoolSizes pointer";
            return false;
        }

        constexpr size_t QuotaTypeCount = static_cast<size_t>(RHIDescriptorQuotaType::Count);
        std::array<bool, QuotaTypeCount> seenTypes{};
        uint64_t resourceDescriptorCount = 0;

        for (uint32_t i = 0; i < quota.PoolSizeCount; ++i)
        {
            const DescriptorPoolSize& size = quota.PoolSizes[i];
            const uint32_t typeIndex = static_cast<uint32_t>(size.Type);
            if (typeIndex >= QuotaTypeCount)
            {
                outError = "Root signature descriptor quota contains an invalid quota type";
                return false;
            }
            if (seenTypes[typeIndex])
            {
                outError = "Root signature descriptor quota contains a duplicate quota type";
                return false;
            }
            seenTypes[typeIndex] = true;

            // A zero quota is treated as undeclared: no descriptor table is generated and no heap is required.
            if (size.DescriptorCount == 0u)
            {
                continue;
            }

            if (size.Type == RHIDescriptorQuotaType::Sampler)
            {
                if (size.DescriptorCount > MaxSamplerDescriptorCount)
                {
                    outError = "Root signature sampler descriptor quota exceeds RHI limit of 2048";
                    return false;
                }
            }
            else
            {
                resourceDescriptorCount += static_cast<uint64_t>(size.DescriptorCount);
                if (resourceDescriptorCount > MaxResourceDescriptorCount)
                {
                    outError = "Root signature resource descriptor quota exceeds RHI limit of 1000000";
                    return false;
                }
            }

            if (pDescriptorHeap == nullptr)
            {
                outError = "Root signature descriptor quota requires a descriptor heap";
                return false;
            }

            uint32_t heapCapacity = 0u;
            for (const DescriptorPoolSize& heapSize : pDescriptorHeap->GetPoolSizes())
            {
                if (heapSize.Type == size.Type)
                {
                    heapCapacity = heapSize.DescriptorCount;
                    break;
                }
            }
            if (heapCapacity == 0u)
            {
                outError = "Root signature descriptor quota type is not present in the descriptor heap";
                return false;
            }
            if (size.DescriptorCount > heapCapacity)
            {
                outError = "Root signature descriptor quota exceeds the descriptor heap capacity";
                return false;
            }

            outQuotaCounts[typeIndex] = size.DescriptorCount;
        }

        return true;
    }
}
