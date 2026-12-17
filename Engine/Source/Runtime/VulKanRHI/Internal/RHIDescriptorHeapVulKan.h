#pragma once

#include "RHIResourceVulKan.h"
#include <RHIDescriptorHeap.h>

namespace RHI
{
    /**
     * @brief Vulkan descriptor pool.
     *
     * One RHI quota pool maps to a single VkDescriptorPool that may mix
     * descriptor types. Descriptor sets are allocated from it later;
     * VkSampler objects themselves do not consume pool memory.
     */
    class DescriptorHeapVulKan : public RHIDescriptorHeap
    {
    public:
        DescriptorHeapVulKan(const VkDevice* InDevice, const DescriptorPoolCreateInfo& InCreateInfo);
        ~DescriptorHeapVulKan() override;

        VkDescriptorPool GetPool() const { return m_Pool; }

    private:
        const VkDevice* m_Device = nullptr;
        VkDescriptorPool m_Pool = VK_NULL_HANDLE;
    };
}
