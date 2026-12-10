#pragma once

#include <memory>

// A loaded backend module is one opaque handle: HMODULE on Windows, the pointer dlopen hands out
// everywhere else. Nothing above Load() needs to know which one it is.
#if defined(_WIN32)
#include <windows.h>
#endif

#include <Subsystem/SubsystemTemplate.h>
#include "RHIDynamicLoader.h"
#include "RHIInterface.h"
#include "IRHIModule.h"

namespace RHI
{
#if defined(_WIN32)
    using ModuleHandle = HMODULE;
#else
    using ModuleHandle = void*;
#endif

    class RHILoader : public SubsystemTemplate<RHILoader,Core::Priority::Core> , public IRHILoader
    {
    public:
        RHILoader() = default;
        ~RHILoader();

        bool Init() override;
        void Uninstall() override;
        
        bool Load(RHIType type) override;
        void Unload() override;
        
        std::unique_ptr<Device> CreateDevice() override;
        std::unique_ptr<SwapChain> CreateSwapChain() override;
        std::unique_ptr<ShaderCompilerBackend> CreateShaderCompilerBackend() override;
        
        bool IsLoaded() const override { return m_Module != nullptr; }
        RHIType GetRHIType() const override { return m_loadedType; }
        
    private:
        ModuleHandle m_Module = nullptr;
        PFN_CreateDevice m_CreateDevice = nullptr;
        PFN_CreateSwapChain m_CreateSwapChain = nullptr;
        PFN_CreateShaderCompilerBackend m_CreateShaderCompilerBackend = nullptr;

        PFN_GetRHIType m_GetRHIType = nullptr;
        RHIType m_loadedType = RHIType::Unknown;
    };
} // namespace RHI