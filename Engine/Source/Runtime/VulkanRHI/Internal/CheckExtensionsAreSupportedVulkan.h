#pragma once
#include <cstring>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>
#include <algorithm>

/**
* @brief VK_KHR_dynamic_rendering is optional in Vulkan 1.2
* It's necessary to ensure that both the extension and the feature flag are present.
*/
inline bool SupportsDynamicRendering(VkPhysicalDevice physicalDevice)
{
    uint32_t extensionCount = 0;
    if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr) != VK_SUCCESS)
    {
        return false;
    }

    std::vector<VkExtensionProperties> extensions(extensionCount);
    if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data()) != VK_SUCCESS)
    {
        return false;
    }

    const bool hasDynamicRenderingExtension = std::any_of(
        extensions.begin(),
        extensions.end(),
        [](const VkExtensionProperties& extension)
        {
            return strcmp(extension.extensionName, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME) == 0;
        });
    if (!hasDynamicRenderingExtension)
    {
        return false;
    }

    VkPhysicalDeviceDynamicRenderingFeaturesKHR dynamicRenderingFeatures{};
    dynamicRenderingFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR;

    VkPhysicalDeviceFeatures2 features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features.pNext = &dynamicRenderingFeatures;
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features);

    return dynamicRenderingFeatures.dynamicRendering == VK_TRUE;
}

/**
* @brief VK_EXT_extended_dynamic_state is optional in Vulkan 1.2
* It's necessary to ensure that both the extension and the feature flag are present.
*/
inline bool SupportsExtendedDynamicState(VkPhysicalDevice physicalDevice)
{
    uint32_t extensionCount = 0;
    if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr) != VK_SUCCESS)
    {
        return false;
    }

    std::vector<VkExtensionProperties> extensions(extensionCount);
    if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data()) != VK_SUCCESS)
    {
        return false;
    }

    const bool hasExtension = std::any_of(
        extensions.begin(),
        extensions.end(),
        [](const VkExtensionProperties& extension)
        {
            return strcmp(extension.extensionName, VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME) == 0;
        });
    if (!hasExtension)
    {
        return false;
    }

    VkPhysicalDeviceExtendedDynamicStateFeaturesEXT extendedDynamicStateFeatures{};
    extendedDynamicStateFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT;

    VkPhysicalDeviceFeatures2 features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features.pNext = &extendedDynamicStateFeatures;
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features);

    return extendedDynamicStateFeatures.extendedDynamicState == VK_TRUE;
}

/**
* @brief VK_KHR_shader_non_semantic_info is optional in Vulkan 1.2.
* Debug SPIR-V with non-semantic debug info requires this extension on Vulkan 1.2.
*/
inline bool SupportsShaderNonSemanticInfo(VkPhysicalDevice physicalDevice)
{
    uint32_t extensionCount = 0;
    if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr) != VK_SUCCESS)
    {
        return false;
    }

    std::vector<VkExtensionProperties> extensions(extensionCount);
    if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data()) != VK_SUCCESS)
    {
        return false;
    }

    return std::any_of(
        extensions.begin(),
        extensions.end(),
        [](const VkExtensionProperties& extension)
        {
            return strcmp(extension.extensionName, VK_KHR_SHADER_NON_SEMANTIC_INFO_EXTENSION_NAME) == 0;
        });
}
