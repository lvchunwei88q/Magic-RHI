// FeiCuiLiuJin ("jade with gilded gold") - a minimal sample.
// One full-screen triangle and one pixel shader. Apart from the vertex buffer it owns no
// resources and samples no textures; the CPU pushes only two values per frame, resolution and
// time, through root constants in b0. Window, paths and assertions all come from Tests/Common,
// so only the rendering body lives here.

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <Subsystem/Subsystem.h>

#include "../Common/TestFramework.h"
#include "../Common/TestPaths.h"
#include "../Common/TestWindow.h"

namespace
{
    // A triangle large enough to cover the screen: the vertices deliberately leave [-1,1] so that
    // clipping leaves exactly the full viewport.
    struct Vertex
    {
        float Position[4];
        float UV[2];
    };

    Vertex kVertices[] =
    {
        { { -1.0f, -1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f } },
        { {  3.0f, -1.0f, 0.0f, 1.0f }, { 2.0f, 1.0f } },
        { { -1.0f,  3.0f, 0.0f, 1.0f }, { 0.0f, -1.0f } },
    };

    std::shared_ptr<RHI::RHIPipelineState> BuildPipeline(RHI::IShaderCompiler* Compiler, RHI::Device* Device,
                                                        RHI::RHIType Backend, const std::string& ShaderDirectory,
                                                        const std::vector<RHI::InputElementDesc>& Layout,
                                                        RHI::RHIRootSignature* RootSignature,
                                                        RHI::RHITextureFormat RenderTargetFormat)
    {
        const auto Compile = [&](const std::string& FileName, const char* Profile, bool bVertexStage) {
            RHI::ShaderBuildRequest Request{};
            Request.options.targetProfile    = Profile;
            Request.options.entryPoint       = "main";
            Request.options.optimize         = true;
            Request.options.debugInfo        = true;
            Request.options.includePaths.push_back(TestPaths::WithTrailingSeparator(ShaderDirectory));
            if (Backend == RHI::RHIType::Vulkan)
            {
                // Vulkan maps root constants onto push constants, so the shader needs a different
                // declaration for the same block.
                Request.options.Macros.push_back({ "FEI_PUSH_CONSTANT", "1" });
                // When DXC emits SPIR-V debug info it derives column numbers from the macro-
                // expanded text and trips its own "column larger than line length" check, so debug
                // info is switched off for SPIR-V.
                Request.options.debugInfo = false;
            }
            Request.source.sourceType        = RHI::ShaderCompileSource::SourceType::SourcePath;
            Request.source.sourceDescription = TestPaths::Join(ShaderDirectory, FileName);
            if (bVertexStage)
            {
                // The vertex stage has to carry the input layout: Vulkan needs it to write the vertex
                // inputs into SPIR-V.
                Request.source.postProcessArgs = std::make_shared<RHI::VertexShaderPostProcessArgs>(Layout);
            }
            return Compiler->BuildShaderArtifacts(Request);
        };

        const RHI::ShaderBuildOutput Vs = Compile("FeiCuiLiuJin_VS.hlsl", "vs_6_0", true);
        ASSERT_TRUE(Vs.result.success, Vs.result.errorMessage);
        const RHI::ShaderBuildOutput Ps = Compile("FeiCuiLiuJin_PS.hlsl", "ps_6_0", false);
        ASSERT_TRUE(Ps.result.success, Ps.result.errorMessage);

        auto VertexShader = Device->CreateVertexShader(Vs.shaderDesc);
        auto PixelShader  = Device->CreatePixelShader(Ps.shaderDesc);
        ASSERT_TRUE(VertexShader && PixelShader);

        RHI::GraphicsPipelineStateDesc Desc = {};
        Desc.pRootSignature         = RootSignature;
        Desc.pInputElementDesc      = const_cast<RHI::InputElementDesc*>(Layout.data());
        Desc.NumInputElements       = static_cast<uint32_t>(Layout.size());
        Desc.pVertexShader          = VertexShader.get();
        Desc.pPixelShader           = PixelShader.get();
        Desc.NumRenderTargets       = 1;
        Desc.RenderTargetFormats[0] = RenderTargetFormat;
        Desc.DepthStencilFormat     = RHI::RHITextureFormat::Unknown;
        Desc.DepthStencilState.DepthEnable      = false;
        Desc.DepthStencilState.DepthWriteEnable = false;
        Desc.RasterizerState.CullMode = RHI::RHICullMode::None; // full-screen triangle, nothing to cull
        return Device->CreateGraphicsPipelineState(Desc);
    }
}

void TestFeiCuiLiuJin()
{
    // Prefer D3D12 and fall back to Vulkan.
    const RHI::RHIType Backend =
        EnumHasAnyFlags(RHI::GetBestAvailableRHI(), RHI::RHIType::D3D12) ? RHI::RHIType::D3D12 : RHI::RHIType::Vulkan;
    std::cout << "Backend: " << RHITypeToString(Backend) << std::endl;

    Core::SubsystemControl::Init();
    {
        const std::filesystem::path ShaderDirectoryPath = TestPaths::ShaderDirectory("FeiCuiLiuJin");
        ASSERT_TRUE(std::filesystem::is_directory(ShaderDirectoryPath), "shader directory found");
        const std::string ShaderDirectory = ShaderDirectoryPath.string();

        TestWindow::SizeState SizeState;
        PLFWwindow* Window = TestWindow::Create(1280, 720, "FeiCuiLiuJin", SizeState);
        ASSERT_TRUE(Window != nullptr, "window created");

        RHIAPILoader* Loader = RHIModule::GetRHILoader();
        ASSERT_TRUE(Loader->Load(Backend));

        // The shader compiler depends on a loaded backend, so it has to be created after Load().
        std::unique_ptr<RHIShaderCompiler> Compiler = RHIModule::CreateShaderCompiler();
        auto Device = Loader->CreateDevice();
        ASSERT_TRUE(Compiler && Device);
        ASSERT_TRUE(Device->Initialize() && Device->IsValid(), "device initialized");

        RHI::SwapChainDesc SwapDesc = {};
        SwapDesc.WindowHandle = TestWindow::GetNativeHandle(Window);
        SwapDesc.Width        = 1280;
        SwapDesc.Height       = 720;
        SwapDesc.VSync        = false;
        SwapDesc.Depth        = RHI::RHISwapChainDepth::ExtraBuffer;
        auto SwapChain = Loader->CreateSwapChain();
        ASSERT_TRUE(SwapChain && SwapChain->Initialize(Device.get(), SwapDesc) && SwapChain->IsValid(), "swap chain created");

        const std::vector<RHI::InputElementDesc> Layout =
        {
            { "POSITION", 0, RHI::RHITextureFormat::R32G32B32A32_FLOAT, 0, RHI::InputElementDesc::APPEND_ALIGNED_ELEMENT,
              RHI::InputClassification::PerVertexData, 0 },
            { "TEXCOORD", 0, RHI::RHITextureFormat::R32G32_FLOAT, 0, RHI::InputElementDesc::APPEND_ALIGNED_ELEMENT,
              RHI::InputClassification::PerVertexData, 0 },
        };

        RHI::BufferDesc VertexDesc;
        VertexDesc.SizeInBytes = sizeof(kVertices);
        VertexDesc.Stride      = sizeof(Vertex);
        VertexDesc.InitialData = kVertices;
        VertexDesc.MemoryType  = RHI::RHIMemoryHeapType::Default;
        VertexDesc.BindFlags   = RHI::BufferBindFlag::VertexBuffer;
        auto VertexBuffer = Device->CreateBuffer(VertexDesc);
        ASSERT_TRUE(VertexBuffer != nullptr, "vertex buffer created");

        // b0: float2 resolution + float time + one padding slot, four 32-bit constants in total.
        RHI::RootSignatureDesc RootDesc;
        RootDesc.Flags = RHI::RootSignatureFlags::AllowInputAssemblerInputLayout;
        RHI::RootParameterDesc Param = {};
        Param.Type                     = RHI::RootParameterType::Constants;
        Param.Visibility               = RHI::ShaderVisibility::All;
        Param.Constants.ShaderRegister = 0;
        Param.Constants.RegisterSpace  = 0;
        Param.Constants.Num32BitValues = 4;
        RootDesc.Parameters.push_back(Param);
        auto RootSignature = Device->CreateRootSignature(RootDesc);
        ASSERT_TRUE(RootSignature != nullptr, "root signature created");

        auto Pipeline = BuildPipeline(Compiler.get(), Device.get(), Backend, ShaderDirectory, Layout,
                                      RootSignature.get(), SwapChain->GetRenderTargetFormat());
        ASSERT_TRUE(Pipeline && Pipeline->IsValid(), "pipeline created");

        std::vector<std::shared_ptr<RHI::RHICommandPool>> Pools(SwapChain->GetBackBufferCount());
        std::vector<std::shared_ptr<RHI::RHICommandList>> Lists(Pools.size());
        for (size_t i = 0; i < Pools.size(); ++i)
        {
            Pools[i] = Device->CreateCommandPool(RHI::RHICmdType::Graphics);
            Lists[i] = Device->CreateCommandList(Pools[i]);
        }

        const auto StartTime = std::chrono::steady_clock::now();
        uint64_t FrameCount  = 0;

        while (!plfwWindowShouldClose(Window))
        {
            plfwPollEvents();
            if (plfwGetKey(Window, PLFW_KEY_ESCAPE) == PLFW_PRESS)
            {
                break;
            }

            // The resize callback already stored the new size in SizeState: rebuild the swap chain
            // before rendering so we never draw into a stale back buffer.
            if (SizeState.bPending)
            {
                SizeState.bPending = false;
                if (SizeState.Width > 0 && SizeState.Height > 0) // minimized, nothing to rebuild
                {
                    Device->GetFrameCommandQueue()->WaitForGPU();
                    SwapChain->Resize(SizeState.Width, SizeState.Height);
                }
                continue;
            }

            Device->GetFrameCommandQueue()->BeginFrame();
            const uint32_t ImageIndex = SwapChain->AcquireNextImage();
            Device->GetFrameCommandQueue()->ResetCommandPoolMemory(Pools[ImageIndex].get());
            auto Requirements = SwapChain->GetGraphicsQueueRequirements();
            Device->GetFrameCommandQueue()->SetGraphicsQueueRequirements(Requirements.get());

            RHI::RHICommandList* CommandList = Lists[ImageIndex].get();
            RHI::RHITexture* BackBuffer      = SwapChain->GetBackBuffer(ImageIndex);

            CommandList->BeginRecording();

            RHI::BarrierDesc ToTarget = {};
            ToTarget.ResourceType           = RHI::BarrierResourceType::Texture;
            ToTarget.Transition.pResource   = BackBuffer;
            ToTarget.Transition.StateBefore = RHI::RHIResourceState::Undefined;
            ToTarget.Transition.StateAfter  = RHI::RHIResourceState::RenderTarget;
            CommandList->ResourceBarrier(1, &ToTarget);

            RHI::RHIRenderingDesc RenderingDesc = {};
            RenderingDesc.NumColorAttachments = 1;
            RenderingDesc.ColorAttachments[0].pView   = SwapChain->GetRenderTargetView(ImageIndex);
            RenderingDesc.ColorAttachments[0].LoadOp  = RHI::RHILoadOp::Clear;
            RenderingDesc.ColorAttachments[0].StoreOp = RHI::RHIStoreOp::Store;
            RenderingDesc.ColorAttachments[0].ClearColor[3] = 1.0f;
            CommandList->BeginRendering(RenderingDesc);

            const float Width  = static_cast<float>(SwapChain->GetWidth());
            const float Height = static_cast<float>(SwapChain->GetHeight());
            RHI::RHIViewport Viewport = { 0.0f, 0.0f, Width, Height, 0.0f, 1.0f };
            RHI::RHIRect Scissor = { 0, 0, Width, Height };
            CommandList->RSSetViewports(1, &Viewport);
            CommandList->RSSetScissorRects(1, &Scissor);
            CommandList->SetGraphicsRootSignature(RootSignature.get());
            CommandList->SetPipelineState(Pipeline.get(), RHI::PipelineStateType::Graphics);

            const float Seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - StartTime).count();
            const float Constants[4] = { Width, Height, Seconds, 0.0f };
            CommandList->SetGraphicsRoot32BitConstants(0, 4, Constants, 0);
            CommandList->IASetPrimitiveTopology(RHI::RHIPrimitiveTopology::TriangleList);
            RHI::RHIVertexBuffer* RawBuffers[] = { VertexBuffer.get() };
            CommandList->IASetVertexBuffers(0, 1, RawBuffers, 0);
            CommandList->Draw(3, 0);

            CommandList->EndRendering();

            RHI::BarrierDesc ToPresent = {};
            ToPresent.ResourceType           = RHI::BarrierResourceType::Texture;
            ToPresent.Transition.pResource   = BackBuffer;
            ToPresent.Transition.StateBefore = RHI::RHIResourceState::RenderTarget;
            ToPresent.Transition.StateAfter  = RHI::RHIResourceState::Present;
            CommandList->ResourceBarrier(1, &ToPresent);
            CommandList->EndRecording();

            Device->GetFrameCommandQueue()->ExecuteCommandLists({ Lists[ImageIndex] });
            Device->GetFrameCommandQueue()->Present();
            Device->GetFrameCommandQueue()->EndFrame();
            ++FrameCount;
        }

        std::cout << "Rendered " << FrameCount << " frames" << std::endl;

        // Release order: stop the GPU first, then command lists -> PSO -> buffer -> root signature
        // -> swap chain -> device.
        Device->GetFrameCommandQueue()->WaitForGPU();
        for (size_t i = 0; i < Pools.size(); ++i)
        {
            Lists[i].reset();
            Pools[i].reset();
        }
        Pipeline.reset();
        VertexBuffer.reset();
        RootSignature.reset();
        SwapChain.reset();
        Device.reset();
        Compiler.reset();

        TestWindow::Destroy(Window);
    }
    Core::SubsystemControl::Uninstall();
}

TEST_MAIN(TestFeiCuiLiuJin)




