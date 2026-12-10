// ========== RHI/Public/RHIDynamicLoader.h ==========

#pragma once
#include <cstdint>
#include <memory>
#include "RHIInterface.h"

namespace RHI
{
    // Entry point signatures. They stay C++ on purpose (they hand back unique_ptr), so they are not
    // exported one by one; the module publishes them through the table below.
    typedef std::unique_ptr<Device>                (*PFN_CreateDevice)();
    typedef std::unique_ptr<SwapChain>             (*PFN_CreateSwapChain)();
    typedef std::unique_ptr<ShaderCompilerBackend> (*PFN_CreateShaderCompilerBackend)();
    typedef RHIType                                (*PFN_GetRHIType)();
    
    /**
    * @brief Everything the backend module exposes to the loader.
    *
    * The module exports a single symbol, GetRHIModuleEntry, which uses C linkage and returns a pointer.
    * These two features make sure that name lookup isn’t mangled on any platform:
    * C-linked functions can’t return C++ classes by value, but they can return a pointer to one,
    * so the entry point itself stays C-style.
    * Bump up CurrentVersion so the loader can reject modules built with an old table.
    */
    struct RHIModuleEntry
    {
        static constexpr uint32_t CurrentVersion = 1;

        uint32_t                        Version                     = CurrentVersion;
        PFN_CreateDevice                CreateDevice                = nullptr;
        PFN_CreateSwapChain             CreateSwapChain             = nullptr;
        PFN_CreateShaderCompilerBackend CreateShaderCompilerBackend = nullptr;
        PFN_GetRHIType                  GetRHIType                  = nullptr;
    };

    typedef const RHIModuleEntry* (*PFN_GetRHIModuleEntry)();
}

// Export decoration for the single symbol a module hands out. A backend defines it, the loader
// resolves it by name with GetProcAddress on Windows and dlsym elsewhere — no .def file involved.
#if defined(_WIN32)
    #define RHI_MODULE_ENTRY __declspec(dllexport)
#elif defined(__GNUC__) && __GNUC__ >= 4
    #define RHI_MODULE_ENTRY __attribute__((visibility("default")))
#else
    #define RHI_MODULE_ENTRY
#endif

extern "C" RHI_MODULE_ENTRY const RHI::RHIModuleEntry* GetRHIModuleEntry();

// Macro definition to unify function call methods
#define CreateDevice_Function           std::unique_ptr<RHI::Device> CreateDevice()
#define CreateSwapChain_Function        std::unique_ptr<RHI::SwapChain> CreateSwapChain()
#define CreateShaderCompilerBackend_Function std::unique_ptr<RHI::ShaderCompilerBackend> CreateShaderCompilerBackend()
#define GetRHIType_Function             RHI::RHIType GetRHIType()
