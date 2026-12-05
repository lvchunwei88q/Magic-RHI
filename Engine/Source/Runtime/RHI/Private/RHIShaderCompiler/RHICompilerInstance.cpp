#include "RHIShaderCompiler.h"
#include "IO.h"

namespace RHI {

ShaderCompileResult DxcCompiler::CompileInternal(
    const CompilerContext& context,
    const std::string& hlslSource,
    const ShaderCompileOptionInternal& options) const
{
    ShaderCompileResult result;
    if (!context.IsInitialized())
    {
        result.errorMessage = "Shader compiler context is not initialized.";
        return result;
    }

    std::wstring wideSource = IO::ToWideString(hlslSource);
    IDxcBlobEncoding* rawSourceBlob = nullptr;
    HRESULT hr = context.utils->CreateBlob(
        wideSource.c_str(),
        static_cast<UINT32>(wideSource.size() * sizeof(wchar_t)),
        DXC_CP_WIDE,
        &rawSourceBlob);

    DxcPtr<IDxcBlobEncoding> sourceBlob(rawSourceBlob);
    if (FAILED(hr) || !sourceBlob)
    {
        result.errorMessage = "Failed to create source blob. HRESULT: " + std::to_string(hr);
        return result;
    }

    DxcBuffer sourceBuffer{};
    sourceBuffer.Ptr = sourceBlob->GetBufferPointer();
    sourceBuffer.Size = sourceBlob->GetBufferSize();
    sourceBuffer.Encoding = DXC_CP_WIDE;

    std::vector<std::wstring> argumentStorage;
    std::vector<const wchar_t*> arguments = BuildArguments(options, argumentStorage);

    IDxcResult* rawDxcResult = nullptr;
    hr = context.compiler->Compile(
        &sourceBuffer,
        arguments.data(),
        static_cast<UINT32>(arguments.size()),
        context.includeHandler.get(),
        IID_PPV_ARGS(&rawDxcResult));

    DxcPtr<IDxcResult> dxcResult(rawDxcResult);
    if (FAILED(hr) || !dxcResult)
    {
        result.errorMessage = "DXC Compile() failed. HRESULT: " + std::to_string(hr);
        return result;
    }

    HRESULT status = E_FAIL;
    if (FAILED(dxcResult->GetStatus(&status)))
    {
        result.errorMessage = "Failed to get shader compilation status.";
        return result;
    }

    IDxcBlobEncoding* rawDiagnostics = nullptr;
    if (SUCCEEDED(dxcResult->GetErrorBuffer(&rawDiagnostics)))
    {
        DxcPtr<IDxcBlobEncoding> diagnostics(rawDiagnostics);
        if (diagnostics && diagnostics->GetBufferSize() > 0)
        {
            const char* message = static_cast<const char*>(diagnostics->GetBufferPointer());
            if (FAILED(status))
            {
                result.errorMessage = message;
            }
            else
            {
                result.warningMessage = message;
            }
        }
    }

    if (FAILED(status))
    {
        if (result.errorMessage.empty())
        {
            result.errorMessage = "Unknown shader compilation error.";
        }
        return result;
    }

    IDxcBlob* rawBytecode = nullptr;
    if (FAILED(dxcResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&rawBytecode), nullptr)) ||
        rawBytecode == nullptr)
    {
        result.errorMessage = "Failed to get shader bytecode.";
        return result;
    }

    DxcPtr<IDxcBlob> bytecode(rawBytecode);

    const uint8_t* data = static_cast<const uint8_t*>(bytecode->GetBufferPointer());
    const size_t byteSize = bytecode->GetBufferSize();
    result.byteCode.assign(data, data + byteSize);
    result.bytecodeSize = byteSize;
    result.success = true;
    return result;
}

std::vector<const wchar_t*> DxcCompiler::BuildArguments(
    const ShaderCompileOptionInternal& options,
    std::vector<std::wstring>& argumentStorage) const
{
    std::vector<const wchar_t*> arguments;
    std::vector<size_t> dynamicArgumentIndices;

    auto addDynamicArgument = [&](const std::string& value)
    {
        dynamicArgumentIndices.push_back(arguments.size());
        argumentStorage.push_back(IO::ToWideString(value));
        arguments.push_back(nullptr);
    };

    if (!options.targetCompilerMode.empty())
    {
        addDynamicArgument(options.targetCompilerMode);
    }

    arguments.push_back(L"-E");
    addDynamicArgument(options.entryPoint);
    arguments.push_back(L"-T");
    addDynamicArgument(options.targetProfile);
    arguments.push_back(options.optimize ? L"-O3" : L"-O0");

    if (options.debugInfo)
    {
        arguments.push_back(DXC_ARG_DEBUG);
        if (options.targetCompilerMode == "-spirv")
        {
            arguments.push_back(L"-fspv-debug=vulkan-with-source");
            arguments.push_back(L"-fspv-extension=SPV_KHR_non_semantic_info");
        }
    }

    arguments.push_back(L"-HV");
    addDynamicArgument(options.DEFAULT_HLSL_VERSION);

    if (options.targetCompilerMode == "-spirv" && !options.SPIR_V_TargetEnv.empty())
    {
        addDynamicArgument("-fspv-target-env=" + options.SPIR_V_TargetEnv);
    }

    if (options.enable16BitTypes)
    {
        arguments.push_back(L"-enable-16bit-types");
    }
    if (options.enableMatrixPacking)
    {
        arguments.push_back(L"-fspv-matrix-packing");
    }

    for (const ShaderMacro& macro : options.Macros)
    {
        arguments.push_back(L"-D");
        addDynamicArgument(macro.name + "=" + macro.definition);
    }

    for (const std::string& path : options.includePaths)
    {
        arguments.push_back(L"-I");
        addDynamicArgument(path);
    }

#if RHI_ENABLE_DEBUG_INFO
    arguments.push_back(DXC_ARG_WARNINGS_ARE_ERRORS);
#endif

    // Resolve c_str pointers only after argumentStorage has finished growing.
    for (size_t i = 0; i < dynamicArgumentIndices.size(); ++i)
    {
        arguments[dynamicArgumentIndices[i]] = argumentStorage[i].c_str();
    }

    return arguments;
}

ShaderCompileResult DxcCompiler::CompileFromString(
    const CompilerContext& context,
    const std::string& hlslSource,
    const ShaderCompileOptionInternal& options) const
{
    return CompileInternal(context, hlslSource, options);
}

ShaderCompileResult DxcCompiler::CompileFromFile(
    const CompilerContext& context,
    const std::string& filePath,
    const ShaderCompileOptionInternal& options) const
{
    const std::wstring widePath = IO::ToWideString(filePath);
    if (!IO::Exists(widePath))
    {
        ShaderCompileResult result;
        result.errorMessage = "Shader file not found: " + filePath;
        return result;
    }

    return CompileInternal(context, IO::ReadAllText(widePath), options);
}

} // namespace RHI
