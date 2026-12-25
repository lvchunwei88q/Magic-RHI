#include "DeviceVulkan.h"

namespace RHI
{
    namespace
    {
    }

    bool ShaderCompilerBackendVulkan::Initialize()
    {
        m_Initialization = InitialState::Initialize;
        return true;
    }

    void ShaderCompilerBackendVulkan::Shutdown()
    {
        m_Initialization = InitialState::Shutdown;
    }

    bool ShaderCompilerBackendVulkan::IsValid() const
    {
        return m_Initialization == InitialState::Initialize;
    }

    ShaderCompileOptionInternal ShaderCompilerBackendVulkan::AddBackendArguments(const ShaderCompileOptions& options)
    {
        ShaderCompileOptionInternal internalOptions = options;
        // The target compiler for DXC SPIR-V is -spirv
        internalOptions.targetCompilerMode = "-spirv";
        internalOptions.SPIR_V_TargetEnv = SPIRVCompileEnvironment().c_str();
        return internalOptions;
    }

    void ShaderCompilerBackendVulkan::PostProcessShader(const ShaderCompileOptions& options, const ShaderPostProcessArgs* postProcessArgs, 
        const ShaderCompileResult& in_result, ShaderCompileResult& out_result)
    {
        // Vulkan doesn't need post-processing
        if(postProcessArgs != nullptr){
            // ... Post-process shader
        }
        out_result = in_result;
    }
    
    ShaderPipelineGenerationMode ShaderCompilerBackendVulkan::GetShaderPipelineGenerationMode()
    {
        return ShaderPipelineGenerationMode{
            ShaderPipelineGenerationMode::ReflectionGenerationMode::Use_CompileResultCache,ShaderPipelineGenerationMode::ShaderSaveMode::Use_UINT32};
    }

    // ==================================================== Tools ====================================================
    std::string ShaderCompilerBackendVulkan::SPIRVCompileEnvironment() const
    {
        // The correspondence between SPIR-V versions and target environments:
        //   vulkan1.0 -> SPIR-V 1.0
        //   vulkan1.1 -> SPIR-V 1.3
        //   vulkan1.2 -> SPIR-V 1.5
        //   vulkan1.3 and above -> SPIR-V 1.6
        uint32_t PhysicalDeviceApiVersion = SharedVulkanContextLoacl.PhysicalDeviceApiVersion;
        uint32_t major = VK_VERSION_MAJOR (PhysicalDeviceApiVersion);
        uint32_t minor = VK_VERSION_MINOR (PhysicalDeviceApiVersion);

        if (major > 1)          return "vulkan1.2"; // The upper limit is fixed, Vk1.2
        if (minor >= 2)         return "vulkan1.2";
        if (minor == 1)         return "vulkan1.1";
        return "vulkan1.0";
    }
}
