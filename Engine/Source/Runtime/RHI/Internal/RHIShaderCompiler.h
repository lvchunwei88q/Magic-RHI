#pragma once

#include "IRHIModule.h"
#include "Common/RHIConfig.h"
#include <CoreMinimal.h>
#include "RHIInterface.h"

#include <windows.h>
#include <cstdint>
#include <memory>

#include <include/dxcapi.h>
#include <wrl/client.h>
using namespace Microsoft::WRL;

namespace RHI {

// Owns all per-compiler DXC objects and the selected backend policy.
// This is an implementation detail, not another kind of IShaderCompiler.
struct CompilerContext
{
    ComPtr<IDxcCompiler3> compiler;
    ComPtr<IDxcUtils> utils;
    ComPtr<IDxcIncludeHandler> includeHandler;
    std::unique_ptr<ShaderCompilerBackend> backend;

    CompilerContext() = default;
    ~CompilerContext();

    CompilerContext(const CompilerContext&) = delete;
    CompilerContext& operator=(const CompilerContext&) = delete;

    bool Initialize();
    bool IsInitialized() const { return m_Initialized; }

private:
    bool m_Initialized = false;
};

// Thin DXC compiler service. Context is passed explicitly so no global or
// thread-local lookup is needed.
class DxcCompiler
{
public:
    ShaderCompileResult CompileFromString(
        const CompilerContext& context,
        const std::string& hlslSource,
        const ShaderCompileOptionInternal& options) const;

    ShaderCompileResult CompileFromFile(
        const CompilerContext& context,
        const std::string& filePath,
        const ShaderCompileOptionInternal& options) const;

private:
    ShaderCompileResult CompileInternal(
        const CompilerContext& context,
        const std::string& hlslSource,
        const ShaderCompileOptionInternal& options) const;

    std::vector<const wchar_t*> BuildArguments(
        const ShaderCompileOptionInternal& options,
        std::vector<std::wstring>& argumentStorage) const;
};

// SPIRV-Cross reflection service. It has no compiler lifecycle or context.
class SPIRVReflector
{
public:
    SPIRVReflection ExtractReflection(const std::vector<uint32_t>& spirv) const;
};

// Public compiler facade implemented through composition.
// BuildShaderArtifacts() is a pipeline, not a raw DXC call: it compiles,
// post-processes, builds the shader description, and optionally reflects.
class ShaderCompiler final : public IShaderCompiler
{
public:
    ShaderCompiler() = default;
    ~ShaderCompiler() override = default;

    bool Initialize();
    ShaderBuildOutput BuildShaderArtifacts(const ShaderBuildRequest& request) override;

private:
    ShaderCompileResult CompileSource(
        const ShaderCompileSource& source,
        const ShaderCompileOptionInternal& options) const;

    CreateShaderDesc CreateShaderDescription(
        const ShaderCompileOptionInternal& options,
        const ShaderCompileResult& result) const;

    bool GenerateReflection(
        const ShaderBuildRequest& request,
        const ShaderCompileOptionInternal& options,
        const ShaderCompileResult& initialResult,
        ShaderBuildOutput& output) const;

    CompilerContext m_Context;
    DxcCompiler m_Compiler;
    SPIRVReflector m_Reflector;
};

} // namespace RHI
