#include <Common/Checker.h>
#include "RHIShaderCompiler.h"

namespace RHI {

CompilerContext::~CompilerContext()
{
    if (backend)
    {
        backend->Shutdown();
    }
}

bool CompilerContext::Initialize()
{
    if (m_Initialized)
    {
        return true;
    }

    if (FAILED(::DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))) ||
        FAILED(::DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))) ||
        FAILED(utils->CreateDefaultIncludeHandler(&includeHandler)))
    {
        Core::ErrorCapture::Capture("Failed to initialize DXC compiler context.");
        return false;
    }

    IRHILoader* loader = IRHIModule::GetRHILoader();
    if (loader == nullptr || !loader->IsLoaded())
    {
        Core::ErrorCapture::Capture("An RHI backend must be loaded before creating a shader compiler.");
        return false;
    }

    backend = loader->CreateShaderCompilerBackend();
    if (backend == nullptr || !backend->Initialize())
    {
        Core::ErrorCapture::Capture("Failed to initialize shader compiler backend.");
        backend.reset();
        return false;
    }

    m_Initialized = true;
    return true;
}

// Initialize the shader compiler context and backend. Returns true if successful, false otherwise.
bool ShaderCompiler::Initialize()
{
    return m_Context.Initialize();
}

std::unique_ptr<IShaderCompiler> IRHIModule::CreateShaderCompiler()
{
    auto compiler = std::make_unique<ShaderCompiler>();
    if (!compiler->Initialize())
    {
        return nullptr;
    }
    return compiler;
}

} // namespace RHI
