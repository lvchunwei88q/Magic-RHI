#include "RHILoader.h"
#include <Utilities/EnumClassFlags.h>
#include <RHI.modules.generated.h>

#include <type_traits>

using namespace Core;
namespace RHI
{
    AUTO_REGISTER(RHILoader);
    
    IRHILoader* IRHIModule::GetRHILoader(){
        return &RHILoader::Get();
    }

    RHILoader::~RHILoader(){}

    namespace {
        bool IsSingleRHIType(RHIType type)
        {
            // if the type is None, it's not a valid single RHI type
            if (type == RHIType::None) return false;
            // Check if the type is Unknown, which is also not a valid single RHI type
            if (type == RHIType::Unknown) return false;

            // Convert the RHIType to its underlying integer representation
            using UnderlyingType = std::underlying_type_t<RHIType>;
            UnderlyingType val = static_cast<UnderlyingType>(type);

            // Check if the value is a power of two, which indicates that only one bit is set
            return (val & (val - 1)) == 0;
        }
    }

    bool RHILoader::Init()
    {
        return true;
    }

    void RHILoader::Uninstall()
    {
        Unload();
    }

    bool RHILoader::Load(RHIType type)
    {   
        if(!IsSingleRHIType(type)){
            ErrorCapture::Capture("Invalid RHI type: " + std::string(RHITypeToString(type)) + ". Only single RHI types are allowed.");
            return false;
        }

        if (m_hModule) {
            if (m_loadedType == type) {
                return true;
            }

            ErrorCapture::Capture("An RHI backend is already loaded. Unload it before loading another backend.");
            return false;
        }

        const char* dllName = nullptr;
        // Determine the DLL name based on the RHI type
        if (EnumHasAnyFlags(type, RHIType::D3D12)) {
            dllName = RHI_D3D12_DLL_FILE;
        }else if (EnumHasAnyFlags(type, RHIType::VulKan)) {
            dllName = RHI_VULKAN_DLL_FILE;
        }else {
            ErrorCapture::Capture("Unsupported RHI type: " + std::string(RHITypeToString(type)));
            return false;
        }
        
        // load dll
        InfoCapture::Capture("Loading RHI DLL: " + std::string(dllName));
        m_hModule = LoadLibraryA(dllName);
        if (!m_hModule) {
            DWORD error = GetLastError();
            ErrorCapture::Capture("Failed to load RHI DLL: " + std::string(dllName) 
                      + " with error code: " + std::to_string(error));
            return false;
        }
        
        // get the module entry table
        PFN_GetRHIModuleEntry getModuleEntry = reinterpret_cast<PFN_GetRHIModuleEntry>(
            GetProcAddress(m_hModule, "GetRHIModuleEntry"));
        if (!getModuleEntry) {
            Unload();
            ErrorCapture::Capture("Failed to load RHI DLL: " + std::string(dllName)
                      + " does not export GetRHIModuleEntry");
            return false;
        }

        const RHIModuleEntry* moduleEntry = getModuleEntry();
        if (!moduleEntry) {
            Unload();
            ErrorCapture::Capture("RHI DLL returned an empty module entry: " + std::string(dllName));
            return false;
        }

        if (moduleEntry->Version < RHIModuleEntry::CurrentVersion) {
            Unload();
            ErrorCapture::Capture("RHI DLL was built against module entry version "
                      + std::to_string(moduleEntry->Version) + ", the loader needs "
                      + std::to_string(RHIModuleEntry::CurrentVersion) + ": " + std::string(dllName));
            return false;
        }

        // take the function pointers out of the table
        m_CreateDevice = moduleEntry->CreateDevice;
        m_CreateSwapChain = moduleEntry->CreateSwapChain;
        m_CreateShaderCompilerBackend = moduleEntry->CreateShaderCompilerBackend;
        m_GetRHIType = moduleEntry->GetRHIType;
        
        if (!m_CreateDevice || !m_CreateSwapChain || !m_CreateShaderCompilerBackend || !m_GetRHIType) {
            Unload();
            ErrorCapture::Capture("Failed to get RHI function pointers");
            return false;
        }
        
        // verify type match
        if (m_GetRHIType() != type) {
            Unload();
            ErrorCapture::Capture("RHI type mismatch: " + std::string(RHITypeToString(type)));
            return false;
        }
        
        InfoCapture::Capture("RHI type match: " + std::string(RHITypeToString(type)));
        
        m_loadedType = type;
        return true;
    }

    void RHILoader::Unload()
    {
        if (m_hModule) {
            FreeLibrary(m_hModule);
            m_hModule = nullptr;
        }
        
        m_CreateDevice = nullptr;
        m_CreateSwapChain = nullptr;
        m_CreateShaderCompilerBackend = nullptr;
        m_GetRHIType = nullptr;
        m_loadedType = RHIType::Unknown;
    }

    std::unique_ptr<Device> RHILoader::CreateDevice()
    {
        if (m_CreateDevice) {
            return m_CreateDevice();
        }
        return nullptr;
    }

    std::unique_ptr<SwapChain> RHILoader::CreateSwapChain()
    {
        if (m_CreateSwapChain) {
            return m_CreateSwapChain();
        }
        return nullptr;
    }

    std::unique_ptr<ShaderCompilerBackend> RHILoader::CreateShaderCompilerBackend()
    {
        if (m_CreateShaderCompilerBackend) {
            return m_CreateShaderCompilerBackend();
        }
        return nullptr;
    }

} // namespace RHI