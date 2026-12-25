#include "RHIResourceD3D12.h"
#include <Common/RHIDefinitions.h>
#include <Common/Checker.h>
#include "RHID3D12.h"

#include <IO.h>

namespace RHI
{
    bool ShaderCompilerBackendD3D12::Initialize()
    {

        m_Initialization = InitialState::Initialize;
        return true;
    }

    void ShaderCompilerBackendD3D12::Shutdown()
    {
        m_Initialization = InitialState::Shutdown;
    }

    bool ShaderCompilerBackendD3D12::IsValid() const
    {
        return m_Initialization == InitialState::Initialize;
    }

    ShaderCompileOptionInternal ShaderCompilerBackendD3D12::AddBackendArguments(const ShaderCompileOptions& options)
    {
        ShaderCompileOptionInternal internalOptions = options;
        // The target compiler for DXC HLSL is empty
        internalOptions.targetCompilerMode = "";
        return internalOptions;
    }

    void ShaderCompilerBackendD3D12::PostProcessShader(const ShaderCompileOptions& options, const ShaderPostProcessArgs* postProcessArgs, 
        const ShaderCompileResult& in_result, ShaderCompileResult& out_result)
    {
        // D3D12 doesn't need post-processing
        if(postProcessArgs != nullptr){
            // ... Post-process shader
        }
        out_result = in_result;
    }

    ShaderPipelineGenerationMode ShaderCompilerBackendD3D12::GetShaderPipelineGenerationMode()
    {
        return ShaderPipelineGenerationMode{
            ShaderPipelineGenerationMode::ReflectionGenerationMode::Use_SourceCacheCompile,ShaderPipelineGenerationMode::ShaderSaveMode::Use_UINT8};
    }

    // ==================================================== Tools ====================================================
    std::string ShaderCompilerBackendD3D12::SPIRVCompileEnvironment() const
    {
        // If we're just generating reflection data or compiling HLSL to SPIR-V bytecode,
        // then we can just fix the version instead of fetching it in real time.
        return "vulkan1.2";
    }
}
