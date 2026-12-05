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

    IDxcCompiler3* rawCompiler = nullptr;
    IDxcUtils* rawUtils = nullptr;
    IDxcIncludeHandler* rawIncludeHandler = nullptr;

    const bool created =
        SUCCEEDED(::DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&rawCompiler))) &&
        SUCCEEDED(::DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&rawUtils))) &&
        SUCCEEDED(rawUtils->CreateDefaultIncludeHandler(&rawIncludeHandler));

    compiler.reset(rawCompiler);
    utils.reset(rawUtils);
    includeHandler.reset(rawIncludeHandler);

    if (!created)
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
