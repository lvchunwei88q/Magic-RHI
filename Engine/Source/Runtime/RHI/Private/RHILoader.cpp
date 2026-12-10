#include "RHILoader.h"
#include <Utilities/EnumClassFlags.h>
#include <RHI.modules.generated.h>

#include <string>
#include <type_traits>

#if !defined(_WIN32)
#include <dlfcn.h>
#endif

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

        // The only place that knows how a module is opened and looked up. Windows keeps the Win32
        // entry points, which already search the executable directory; elsewhere the search path is
        // the caller's responsibility, so the module name has to be reachable (same directory, an
        // rpath entry, or LD_LIBRARY_PATH).
#if defined(_WIN32)
        ModuleHandle OpenModule(const char* name)
        {
            return LoadLibraryA(name);
        }

        void CloseModule(ModuleHandle module)
        {
            FreeLibrary(module);
        }

        void* LoadSymbol(ModuleHandle module, const char* symbol)
        {
            return reinterpret_cast<void*>(GetProcAddress(module, symbol));
        }

        std::string GetModuleError()
        {
            return "error code " + std::to_string(GetLastError());
        }
#else
        ModuleHandle OpenModule(const char* name)
        {
            return dlopen(name, RTLD_NOW | RTLD_LOCAL);
        }

        void CloseModule(ModuleHandle module)
        {
            // dlclose only drops this reference; a module holding static objects or threads may stay
            // mapped for the lifetime of the process.
            dlclose(module);
        }

        void* LoadSymbol(ModuleHandle module, const char* symbol)
        {
            return dlsym(module, symbol);
        }

        std::string GetModuleError()
        {
            const char* error = dlerror();
            return error ? std::string(error) : std::string("no error reported");
        }
#endif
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

        if (m_Module) {
            if (m_loadedType == type) {
                return true;
            }

            ErrorCapture::Capture("An RHI backend is already loaded. Unload it before loading another backend.");
            return false;
        }

        const char* moduleName = nullptr;
        // Determine the module name based on the RHI type
        if (EnumHasAnyFlags(type, RHIType::D3D12)) {
            moduleName = RHI_D3D12_MODULE_FILE;
        }else if (EnumHasAnyFlags(type, RHIType::VulKan)) {
            moduleName = RHI_VULKAN_MODULE_FILE;
        }else {
            ErrorCapture::Capture("Unsupported RHI type: " + std::string(RHITypeToString(type)));
            return false;
        }

        // A platform without that backend gets an empty name from the generated header, which must be
        // reported here rather than turned into a load attempt.
        if (!moduleName || moduleName[0] == '\0') {
            ErrorCapture::Capture("No RHI module is built for " + std::string(RHITypeToString(type))
                      + " on this platform");
            return false;
        }
        
        // load module
        InfoCapture::Capture("Loading RHI module: " + std::string(moduleName));
        m_Module = OpenModule(moduleName);
        if (!m_Module) {
            ErrorCapture::Capture("Failed to load RHI module: " + std::string(moduleName)
                      + " with " + GetModuleError());
            return false;
        }
        
        // get the module entry table
        PFN_GetRHIModuleEntry getModuleEntry = reinterpret_cast<PFN_GetRHIModuleEntry>(
            LoadSymbol(m_Module, "GetRHIModuleEntry"));
        if (!getModuleEntry) {
            Unload();
            ErrorCapture::Capture("Failed to load RHI module: " + std::string(moduleName)
                      + " does not export GetRHIModuleEntry");
            return false;
        }

        const RHIModuleEntry* moduleEntry = getModuleEntry();
        if (!moduleEntry) {
            Unload();
            ErrorCapture::Capture("RHI module returned an empty entry table: " + std::string(moduleName));
            return false;
        }

        if (moduleEntry->Version < RHIModuleEntry::CurrentVersion) {
            Unload();
            ErrorCapture::Capture("RHI module was built against module entry version "
                      + std::to_string(moduleEntry->Version) + ", the loader needs "
                      + std::to_string(RHIModuleEntry::CurrentVersion) + ": " + std::string(moduleName));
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
        if (m_Module) {
            CloseModule(m_Module);
            m_Module = nullptr;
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