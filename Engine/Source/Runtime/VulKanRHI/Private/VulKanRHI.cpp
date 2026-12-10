// ========== VulKanRHI/Private/VulKanRHI.cpp ==========

#include <RHIDynamicLoader.h>
#include "RHIVulKan.h"

namespace RHI
{
    namespace
    {
        // The entry points are internal to the module now: the loader reaches them through
        // GetRHIModuleEntry below, so they carry no export decoration of their own.
        CreateDevice_Function
        {
            auto device = std::make_unique<DeviceVulKan>();
            if (device) {
                return device;
            }
            return nullptr;
        }

        CreateSwapChain_Function
        {
            auto swapChain = std::make_unique<SwapChainVulKan>();
            if (swapChain) {
                return swapChain;
            }
            return nullptr;
        }

        CreateShaderCompilerBackend_Function
        {
            auto shaderCompilerBackend = std::make_unique<ShaderCompilerBackendVulKan>();
            if (shaderCompilerBackend) {
                return shaderCompilerBackend;
            }
            return nullptr;
        }

        GetRHIType_Function
        {
            return RHIType::VulKan;
        }

        // One table, one exported symbol. Adding an entry point means adding a field here and in
        // RHIModuleEntry, and nothing on the export side.
        const RHIModuleEntry ModuleEntry =
        {
            .Version                     = RHIModuleEntry::CurrentVersion,
            .CreateDevice                = &CreateDevice,
            .CreateSwapChain             = &CreateSwapChain,
            .CreateShaderCompilerBackend = &CreateShaderCompilerBackend,
            .GetRHIType                  = &GetRHIType,
        };
    }

    extern "C" RHI_MODULE_ENTRY const RHIModuleEntry* GetRHIModuleEntry()
    {
        return &ModuleEntry;
    }
}