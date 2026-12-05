#pragma once

#include <memory>
#include "Common/RHI_API.h"
#include "Common/RHIDefinitions.h"
#include "RHIPlatformDetection.h"

namespace RHI
{
    class Device;
    class SwapChain;
    class ShaderCompilerBackend;
    class IRHILoader;
    class IShaderCompiler;

    // A single, self-contained shader build request.
    struct ShaderBuildRequest
    {
        ShaderCompileOptions options;
        ShaderCompileSource source;
        bool generateReflection = false;
    };

    // All products of one build are returned together: the compile result, the
    // shader description, and (when requested) reflection. No global or
    // thread-local "last compile" cache is required.
    struct ShaderBuildOutput
    {
        ShaderCompileResult result;
        CreateShaderDesc shaderDesc;
        SPIRVReflection reflection;
    };

    class RHI_API IRHIModule
    {
    public:
        virtual ~IRHIModule() = default;

        static IRHILoader* GetRHILoader();

        // Creates a compiler that owns its DXC context and backend policy.
        // A compiler must be used by only one thread at a time. Use one compiler
        // instance per worker thread for concurrent compilation.
        static std::unique_ptr<IShaderCompiler> CreateShaderCompiler();
    };

    class RHI_API IRHILoader
    {
    public:
        virtual ~IRHILoader() = default;

        // Although RHIType is a bitmask, Load accepts exactly one backend.
        virtual bool Load(RHIType type) = 0;
        virtual void Unload() = 0;

        virtual std::unique_ptr<Device> CreateDevice() = 0;
        virtual std::unique_ptr<SwapChain> CreateSwapChain() = 0;
        virtual std::unique_ptr<ShaderCompilerBackend> CreateShaderCompilerBackend() = 0;

        virtual bool IsLoaded() const = 0;
        virtual RHIType GetRHIType() const = 0;
    };

    // Public high-level compiler interface. DXC, reflection and backend policy
    // are internal implementation details rather than parallel compiler types.
    class RHI_API IShaderCompiler
    {
    public:
        virtual ~IShaderCompiler() = default;

        // Runs one full build: invoke DXC, apply backend post-processing, produce
        // the shader description, and optionally generate reflection.
        virtual ShaderBuildOutput BuildShaderArtifacts(const ShaderBuildRequest& request) = 0;
    };

} // namespace RHI

using RHIModule = RHI::IRHIModule;
using RHIAPILoader = RHI::IRHILoader;
using RHIShaderCompiler = RHI::IShaderCompiler;
