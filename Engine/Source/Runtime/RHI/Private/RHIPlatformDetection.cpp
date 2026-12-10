#include "RHIPlatformDetection.h"

// Each platform answers the same question with its own loader: probing a backend means checking that
// the loader library can be opened, nothing more.
#if RHI_PLATFORM_SUPPORTED_WINDOWS
#include <windows.h>
#elif RHI_PLATFORM_SUPPORTED_LINUX
#include <dlfcn.h>
#endif

#if RHI_PLATFORM_SUPPORTED_WINDOWS
static bool IsD3D12Available()
{
    static bool available = ([]() {
        HMODULE dll = LoadLibraryA("d3d12.dll");
        if (dll) FreeLibrary(dll);
        return dll != nullptr;
    })();
    return available;
}
#endif

// Vulkan is the cross-platform backend, so this probe runs everywhere; only the loader library name
// differs, and on Linux the distribution decides between the versioned and the development name.
static bool IsVulkanAvailable()
{
    static bool available = ([]() {
#if RHI_PLATFORM_SUPPORTED_WINDOWS
        HMODULE dll = LoadLibraryA("vulkan-1.dll");
        if (dll) FreeLibrary(dll);
        return dll != nullptr;
#else
        const char* Candidates[] = { "libvulkan.so.1", "libvulkan.so" };
        for (const char* Candidate : Candidates)
        {
            void* Handle = dlopen(Candidate, RTLD_NOW | RTLD_LOCAL);
            if (Handle)
            {
                dlclose(Handle);
                return true;
            }
        }
        return false;
#endif
    })();
    return available;
}

namespace RHI
{
    RHIType GetBestAvailableRHI()
    {
        RHIType bestRHI = RHIType::None;
        // Check for the availability of RHI types in order of preference
#if RHI_PLATFORM_SUPPORTED_WINDOWS // Windows platform
        if (IsD3D12Available()) bestRHI |= RHIType::D3D12;
#endif
        // Vulkan is cross-platform, so we can check for it on all platforms
        if (IsVulkanAvailable()) bestRHI |= RHIType::VulKan;

        // If no RHI is available, return Unknown
        if (bestRHI == RHIType::None) 
            bestRHI = RHIType::Unknown; 
        
        return bestRHI;
    }
}