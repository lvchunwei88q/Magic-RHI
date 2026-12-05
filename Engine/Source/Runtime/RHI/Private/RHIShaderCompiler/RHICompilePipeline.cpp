#include <Common/Checker.h>
#include "CoreMinimal.h"
#include "RHIShaderCompiler.h"

#include <cstring>
#include <type_traits>

namespace RHI {
    namespace {

        ShaderCompileOutput MakeErrorOutput(const std::string& message)
        {
            ShaderCompileOutput output;
            output.result.errorMessage = message;
            Core::ErrorCapture::Capture(message);
            return output;
        }

        std::vector<uint32_t> ConvertBytesToWords(const std::vector<uint8_t>& bytes)
        {
            if (bytes.empty() || bytes.size() % sizeof(uint32_t) != 0)
            {
                return {};
            }

            std::vector<uint32_t> words(bytes.size() / sizeof(uint32_t));
            std::memcpy(words.data(), bytes.data(), bytes.size());
            return words;
        }

        size_t GetShaderDescByteSize(const CreateShaderDesc& desc)
        {
            return std::visit(
                [](const auto& bytecode)
                {
                    using VectorType = std::decay_t<decltype(bytecode)>;
                    return bytecode.size() * sizeof(typename VectorType::value_type);
                },
                desc.byteCode);
        }

    } // namespace

    ShaderCompileResult ShaderCompiler::CompileSource(
        const ShaderCompileSource& source,
        const ShaderCompileOptionInternal& options) const
    {
        switch (source.sourceType)
        {
        case ShaderCompileSource::SourceType::SourcePath:
            return m_Compiler.CompileFromFile(m_Context, source.sourceDescription, options);
        case ShaderCompileSource::SourceType::SourceCode:
            return m_Compiler.CompileFromString(m_Context, source.sourceDescription, options);
        default:
        {
            ShaderCompileResult result;
            result.errorMessage = "Unsupported shader source type.";
            return result;
        }
        }
    }

    CreateShaderDesc ShaderCompiler::CreateShaderDescription(
        const ShaderCompileOptionInternal& options,
        const ShaderCompileResult& result) const
    {
        CreateShaderDesc desc;
        desc.entryPoint = options.entryPoint;

        if (!result.success || result.byteCode.empty())
        {
            return desc;
        }

        const ShaderPipelineGenerationMode mode = m_Context.backend->GetShaderPipelineGenerationMode();
        switch (mode.saveMode)
        {
        case ShaderPipelineGenerationMode::ShaderSaveMode::Use_UINT8:
            desc.byteCode.emplace<std::vector<uint8_t>>(result.byteCode);
            break;
        case ShaderPipelineGenerationMode::ShaderSaveMode::Use_UINT32:
        {
            std::vector<uint32_t> words = ConvertBytesToWords(result.byteCode);
            if (words.empty())
            {
                Core::ErrorCapture::Capture("SPIR-V bytecode is empty or not aligned to 32 bits.");
                return CreateShaderDesc{};
            }
            desc.byteCode.emplace<std::vector<uint32_t>>(std::move(words));
            break;
        }
        default:
            Core::ErrorCapture::Capture("Unknown shader bytecode save mode.");
            return CreateShaderDesc{};
        }

        return desc;
    }

    bool ShaderCompiler::GenerateReflection(
        const ShaderCompileRequest& request,
        const ShaderCompileOptionInternal& options,
        const ShaderCompileResult& initialResult,
        ShaderCompileOutput& output) const
    {
        ShaderCompilerBackend* backend = m_Context.backend.get();
        const ShaderPipelineGenerationMode mode = backend->GetShaderPipelineGenerationMode();
        ShaderCompileResult reflectionResult;

        switch (mode.generationMode)
        {
        case ShaderPipelineGenerationMode::ReflectionGenerationMode::Use_CompileResultCache:
            reflectionResult = output.result;
            break;
        case ShaderPipelineGenerationMode::ReflectionGenerationMode::Use_InitialCompileCache:
            reflectionResult = initialResult;
            break;
        case ShaderPipelineGenerationMode::ReflectionGenerationMode::Use_SourceCacheCompile:
        {
            ShaderCompileOptionInternal reflectionOptions = options;
            reflectionOptions.targetCompilerMode = "-spirv";
            reflectionOptions.SPIR_V_TargetEnv = backend->SPIRVCompileEnvironment();
            reflectionResult = CompileSource(request.source, reflectionOptions);
            break;
        }
        default:
            output.result.success = false;
            output.result.errorMessage = "Unknown SPIR-V reflection generation mode.";
            return false;
        }

        if (!reflectionResult.success)
        {
            output.result.success = false;
            output.result.errorMessage =
                "Failed to generate SPIR-V for reflection: " + reflectionResult.errorMessage;
            return false;
        }

        const std::vector<uint32_t> spirv = ConvertBytesToWords(reflectionResult.byteCode);
        if (spirv.empty())
        {
            output.result.success = false;
            output.result.errorMessage = "Reflection requires non-empty, 32-bit aligned SPIR-V bytecode.";
            return false;
        }

        output.reflection = m_Reflector.ExtractReflection(spirv);
        return true;
    }

    ShaderCompileOutput ShaderCompiler::Compile(const ShaderCompileRequest& request)
    {
        if (!m_Context.IsInitialized() || m_Context.backend == nullptr ||
            !m_Context.backend->IsValid())
        {
            return MakeErrorOutput("Shader compiler is not initialized.");
        }

        if (request.source.postProcessArgs != nullptr &&
            !request.source.postProcessArgs->IsValid())
        {
            return MakeErrorOutput("Shader post-process arguments are invalid.");
        }

        ShaderCompilerBackend* backend = m_Context.backend.get();
        const ShaderCompileOptionInternal internalOptions =
            backend->AddBackendArguments(request.options);

        ShaderCompileOutput output;
        const ShaderCompileResult initialResult = CompileSource(request.source, internalOptions);
        if (!initialResult.success)
        {
            output.result = initialResult;
            Core::ErrorCapture::Capture(initialResult.errorMessage);
            return output;
        }

        backend->PostProcessShader(
            request.options,
            request.source.postProcessArgs.get(),
            initialResult,
            output.result);

        if (!output.result.success)
        {
            if (output.result.errorMessage.empty())
            {
                output.result.errorMessage = "Shader post-processing failed.";
            }
            Core::ErrorCapture::Capture(output.result.errorMessage);
            return output;
        }

        if (!output.result.warningMessage.empty())
        {
            Core::WarningCapture::Capture(output.result.warningMessage);
        }

        output.shaderDesc = CreateShaderDescription(internalOptions, output.result);
        if (GetShaderDescByteSize(output.shaderDesc) == 0)
        {
            output.result.success = false;
            if (output.result.errorMessage.empty())
            {
                output.result.errorMessage = "Shader compilation produced an empty shader description.";
            }
            return output;
        }

        if (request.generateReflection &&
            !GenerateReflection(request, internalOptions, initialResult, output))
        {
            Core::ErrorCapture::Capture(output.result.errorMessage);
            return output;
        }

        return output;
    }

} // namespace RHI
