#include <Subsystem/Subsystem.h>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <IO.h>

#include "../Common/TestFramework.h"
#include "../Common/TestPaths.h"
#include "../Common/TestWindow.h"

std::string GetRHIWindowName(RHI::RHIType type)
{
    if (EnumHasAnyFlags(type, RHI::RHIType::None)) {
        return "RHI None Window";
    }else if (EnumHasAnyFlags(type, RHI::RHIType::D3D12)) {
        return "RHI D3D12 Window";
    }else if (EnumHasAnyFlags(type, RHI::RHIType::Vulkan)) {
        return "RHI Vulkan Window";
    }else if (EnumHasAnyFlags(type, RHI::RHIType::Unknown)) {
        return "RHI Unknown Window";
    }else{
        return "RHI Unknown Window";
    }
}


void RunHelloTriangleTest(RHI::RHIType type)
{
    {
        struct Vertex
        {
            float Position[4];  // XYZW
            float Color[4];     // RGBA
        };

        std::cout << "Engine Version: " << Core::Core::GetVersion() << std::endl;
        std::cout << "Backend: " << RHITypeToString(type) << std::endl;

        Core::SubsystemControl::Init();

        { // register core log capture
            Core::ErrorCapture::RegisterCaptureFunction([](const std::string& Message){
                std::cout << "Error: " << Message << std::endl;
            });
            Core::WarningCapture::RegisterCaptureFunction([](const std::string& Message){
                std::cout << "Warning: " << Message << std::endl;
            });
            Core::InfoCapture::RegisterCaptureFunction([](const std::string& Message){
                std::cout << "Info: " << Message << std::endl;
            });
        }

        std::string windowName = GetRHIWindowName(type);

        TestWindow::SizeState SizeState;
        PLFWwindow* window = TestWindow::Create(800, 600, windowName, SizeState);
        EXPECT_TRUE(window != nullptr);

        // The RHI still takes the native handle; PLFW owns the window and its message pump.
        RHI::NativeWindowHandle windowHandle = TestWindow::GetNativeHandle(window);
        ASSERT_TRUE(windowHandle.Window != 0);
        
        std::cout << "Initializing Device..." << std::endl;

        RHIAPILoader* loader = RHIModule::GetRHILoader();
        
        // load RHI DLL and verify success
        ASSERT_TRUE(loader->Load(type));

        std::unique_ptr<RHIShaderCompiler> compiler = RHIModule::CreateShaderCompiler();
        ASSERT_TRUE(compiler != nullptr);

        auto device = loader->CreateDevice();
        ASSERT_TRUE(device && device->Initialize() && device->IsValid());
        
        std::cout << "Feature Level: " << GetFeatureLevelName(device->GetFeatureLevel()) << std::endl;
        std::cout << "Shader Model Version: " << ShaderModelToString(device->GetShaderModelVersion()) << std::endl;
        std::wcout << L"Device initialized successfully: " << device->GetAdapterName() << std::endl;

        RHI::SwapChainDesc swapChainDesc = {};
        swapChainDesc.WindowHandle = windowHandle;
        swapChainDesc.Width = 800;
        swapChainDesc.Height = 600;
        swapChainDesc.VSync = false;
        
        auto swapChain = loader->CreateSwapChain();
        ASSERT_TRUE(swapChain && swapChain->Initialize(device.get(), swapChainDesc) && swapChain->IsValid());
        
        std::cout << "SwapChain created successfully!" << std::endl;

        uint64_t frequency = 0;
        device->GetFrameCommandQueue()->GetTimestampFrequency(&frequency);
        std::cout << "Timestamp Frequency: " << frequency << std::endl;

        Vertex tvertices[] = {
            { {  0.0f,  0.5f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
            { {  0.5f, -0.5f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
            { { -0.5f, -0.5f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } }
        };

        std::vector<RHI::InputElementDesc> inputLayout = 
        {
            { "POSITION", 0, RHI::RHITextureFormat::R32G32B32A32_FLOAT, 0, RHI::InputElementDesc::APPEND_ALIGNED_ELEMENT,
                RHI::InputClassification::PerVertexData, 0 },
            { "COLOR", 0, RHI::RHITextureFormat::R32G32B32A32_FLOAT, 0, RHI::InputElementDesc::APPEND_ALIGNED_ELEMENT,
                RHI::InputClassification::PerVertexData, 0 },
        };

        RHI::BufferDesc vbdesc;
        vbdesc.SizeInBytes = sizeof(Vertex) * 3;
        vbdesc.Stride = sizeof(Vertex);
        vbdesc.InitialData = tvertices;
        vbdesc.MemoryType = RHI::RHIMemoryHeapType::Default;
        vbdesc.BindFlags = RHI::BufferBindFlag::VertexBuffer;
        std::shared_ptr<RHI::RHIVertexBuffer> vertexBuffer = device->CreateBuffer(vbdesc);
        
        ASSERT_TRUE(vertexBuffer != nullptr);
        std::cout << "VertexBuffer created successfully!" << std::endl;

        // The triangle is drawn through the index buffer, so every run exercises IASetIndexBuffer and
        // DrawIndexed. Uint16 keeps the 2-byte index path covered.
        uint16_t indices[3] = { 0, 1, 2 };
        RHI::BufferDesc ibdesc;
        ibdesc.SizeInBytes = sizeof(indices);
        ibdesc.Stride = sizeof(uint16_t);
        ibdesc.InitialData = indices;
        ibdesc.MemoryType = RHI::RHIMemoryHeapType::Default;
        ibdesc.BindFlags = RHI::BufferBindFlag::IndexBuffer;
        std::shared_ptr<RHI::RHIIndexBuffer> indexBuffer = device->CreateBuffer(ibdesc);

        ASSERT_TRUE(indexBuffer != nullptr);
        std::cout << "IndexBuffer created successfully!" << std::endl;
        
        std::cout << "Shader compilation..." << std::endl;
        
        const IO::path ShaderDir = TestPaths::ShaderDirectory("TestHelloTriangle");
        const std::string ShaderPath = ShaderDir.string();
        const std::string vsshaderPath = (ShaderDir / "testVS.hlsl").string();
        const std::string psshaderPath = (ShaderDir / "testPS.hlsl").string();
        
        RHI::ShaderCompileOptions vsOption{};
        vsOption.targetProfile = "vs_6_0";
        vsOption.debugInfo = true;
        vsOption.optimize = true;
        vsOption.entryPoint = "main";
        vsOption.includePaths.push_back(TestPaths::WithTrailingSeparator(ShaderPath));

        RHI::ShaderCompileOptions psOption{};
        psOption.targetProfile = "ps_6_0";
        psOption.debugInfo = true;
        psOption.optimize = true;
        psOption.entryPoint = "main";
        psOption.includePaths.push_back(TestPaths::WithTrailingSeparator(ShaderPath));

        RHI::ShaderBuildRequest vsRequest{};
        vsRequest.options = vsOption;
        vsRequest.source.sourceType = RHI::ShaderCompileSource::SourceType::SourcePath;
        vsRequest.source.sourceDescription = vsshaderPath;
        vsRequest.source.postProcessArgs = std::make_shared<RHI::VertexShaderPostProcessArgs>(inputLayout);
        RHI::ShaderBuildOutput vsOutput = compiler->BuildShaderArtifacts(vsRequest);

        RHI::ShaderBuildRequest psRequest{};
        psRequest.options = psOption;
        psRequest.source.sourceType = RHI::ShaderCompileSource::SourceType::SourcePath;
        psRequest.source.sourceDescription = psshaderPath;
        psRequest.generateReflection = true;
        RHI::ShaderBuildOutput psOutput = compiler->BuildShaderArtifacts(psRequest);

        const RHI::ShaderCompileResult& vsResult = vsOutput.result;
        const RHI::ShaderCompileResult& psResult = psOutput.result;

        if (!vsResult.success || !psResult.success) {
            std::cerr << "\n Compilation failed!" << std::endl;
            std::cerr << "Error: " << vsResult.errorMessage + " or " + psResult.errorMessage << std::endl;
            // If the compilation fails, use EXPECT_FALSE to let the test framework record the failure,
            // then return to prevent a crash.
            EXPECT_FALSE(!vsResult.success || !psResult.success);
            return;
        }

        if (!vsResult.warningMessage.empty() || !psResult.warningMessage.empty()) {
            std::cout << "Warnings: " << (vsResult.warningMessage.empty() ? "" : vsResult.warningMessage) +
                        " or " + (psResult.warningMessage.empty() ? "" : psResult.warningMessage) << std::endl;
        }

        std::shared_ptr<RHI::RHIVertexShader> vertexShader = device->CreateVertexShader(vsOutput.shaderDesc);
        std::shared_ptr<RHI::RHIPixelShader> pixelShader = device->CreatePixelShader(psOutput.shaderDesc);

        ASSERT_TRUE(vertexShader && pixelShader);
        std::cout << "VertexShader, PixelShader compiled successfully!" << std::endl;

        RHI::RootSignatureDesc rootDesc;
        rootDesc.Flags = RHI::RootSignatureFlags::AllowInputAssemblerInputLayout;

        auto rootSignature = device->CreateRootSignature(rootDesc);
        ASSERT_TRUE(rootSignature && rootSignature->IsValid());
        std::cout << "RootSignature created successfully!" << std::endl;

        RHI::GraphicsPipelineStateDesc graphicsDesc = {};
        graphicsDesc.pRootSignature = rootSignature.get();
        graphicsDesc.pInputElementDesc = inputLayout.data();
        graphicsDesc.NumInputElements = inputLayout.size();
        graphicsDesc.pVertexShader = vertexShader.get();
        graphicsDesc.pPixelShader = pixelShader.get();
        graphicsDesc.NumRenderTargets = 1;
        graphicsDesc.RenderTargetFormats[0] = swapChain->GetRenderTargetFormat();
        graphicsDesc.DepthStencilFormat = RHI::RHITextureFormat::Unknown;
        // No depth buffer is bound anywhere in this test, so depth testing must be off explicitly.
        graphicsDesc.DepthStencilState.DepthEnable = false;
        graphicsDesc.DepthStencilState.DepthWriteEnable = false;       

        auto graphicsPSO = device->CreateGraphicsPipelineState(graphicsDesc);
        ASSERT_TRUE(graphicsPSO && graphicsPSO->IsValid());
        std::cout << "GraphicsPipelineState created successfully!" << std::endl;

        // A valid PSO with a different render target format. Binding it inside the swap chain
        // rendering scope must be rejected by the RHI layer before either backend records the draw.
        RHI::GraphicsPipelineStateDesc mismatchedDesc = graphicsDesc;
        mismatchedDesc.RenderTargetFormats[0] = RHI::RHITextureFormat::R16G16B16A16_FLOAT;
        auto mismatchedPSO = device->CreateGraphicsPipelineState(mismatchedDesc);
        ASSERT_TRUE(mismatchedPSO && mismatchedPSO->IsValid());

        // An Unknown render target format must be rejected while creating the PSO, before the
        // backend maps it to D3D12/Vulkan.
        RHI::GraphicsPipelineStateDesc invalidDesc = graphicsDesc;
        invalidDesc.RenderTargetFormats[0] = RHI::RHITextureFormat::Unknown;
        ExpectingToThrow<std::exception>([&] {
            device->CreateGraphicsPipelineState(invalidDesc);
        }, "PSO creation rejects an Unknown render target format");

        // One pool and one list per swap chain image. The count comes from the swap chain, because
        // Vulkan may hand back more images than we asked for while D3D12 is fixed at BufferCount.
        std::vector<std::shared_ptr<RHI::RHICommandPool>> cmdPools;
        std::vector<std::shared_ptr<RHI::RHICommandList>> cmdLists;

        // Nothing in this scene changes between frames: same pipeline, same buffers, same viewport,
        // same clear colour, and the entry barrier is written as RHIResourceState::Undefined, which is
        // legal from any previous layout. So each back buffer is recorded exactly once and that same
        // command list is submitted again every time the image comes back around. Re-recording it
        // every frame was pure CPU cost.
        // Resize invalidates the views and the viewport, so the lists are rebuilt there.
        auto BuildAndRecordCommandLists = [&]()
        {
            cmdLists.clear();
            cmdPools.clear();

            const uint32_t Count = swapChain->GetBackBufferCount();
            cmdPools.resize(Count);
            cmdLists.resize(Count);

            for (uint32_t i = 0; i < Count; ++i)
            {
                cmdPools[i] = device->CreateCommandPool (RHI::RHICmdType::Graphics);
                cmdLists[i] = device->CreateCommandList (cmdPools[i]);
                ASSERT_TRUE (cmdLists[i] && cmdLists[i].get () != nullptr);

                RHI::RHICommandList* cl = cmdLists[i].get();
                RHI::RHITexture* BackBufferTexture = swapChain->GetBackBuffer(i);

                cl->BeginRecording ();

                if (i == 0)
                {
                    ExpectingToThrow<std::exception>([&] {
                        cl->SetPipelineState(graphicsPSO.get(), RHI::PipelineStateType::Graphics);
                    }, "SetPipelineState must reject a graphics PSO bound outside a rendering scope");
                }

                RHI::BarrierDesc barrier = {};
                barrier.Type                        = RHI::ResourceBarrierType::Transition;
                barrier.ResourceType                = RHI::BarrierResourceType::Texture;
                barrier.Flags                       = RHI::ResourceBarrierFlags::None;
                barrier.Transition.pResource        = BackBufferTexture;
                barrier.Transition.Subresource      = 0;
                barrier.Transition.StateBefore      = RHI::RHIResourceState::Undefined;
                barrier.Transition.StateAfter       = RHI::RHIResourceState::RenderTarget;

                cl->ResourceBarrier(1, &barrier);

                RHI::RHIRenderTargetView* pRTV = swapChain->GetRenderTargetView(i);
                RHI::RHIRenderingDesc renderingDesc = {};
                renderingDesc.NumColorAttachments = 1;
                renderingDesc.ColorAttachments[0].pView = pRTV;
                renderingDesc.ColorAttachments[0].LoadOp = RHI::RHILoadOp::Clear;
                renderingDesc.ColorAttachments[0].StoreOp = RHI::RHIStoreOp::Store;
                renderingDesc.ColorAttachments[0].ClearColor[0] = 0.0f;
                renderingDesc.ColorAttachments[0].ClearColor[1] = 0.0f;
                renderingDesc.ColorAttachments[0].ClearColor[2] = 0.0f;
                renderingDesc.ColorAttachments[0].ClearColor[3] = 1.0f;
                cl->BeginRendering(renderingDesc);

                cl->SetGraphicsRootSignature(rootSignature.get());
                cl->SetPipelineState(graphicsPSO.get(), RHI::PipelineStateType::Graphics);

                // Replacing a valid PSO with a mismatched one must be rejected without disturbing
                // the PSO already bound.
                if (i == 0)
                {
                    bool bMismatchRejected = false;
                    std::string mismatchMessage;
                    try
                    {
                        cl->SetPipelineState(mismatchedPSO.get(), RHI::PipelineStateType::Graphics);
                    }
                    catch (const std::exception& e)
                    {
                        bMismatchRejected = true;
                        mismatchMessage = e.what();
                    }
                    ASSERT_TRUE(bMismatchRejected, "SetPipelineState must reject a PSO whose render target format differs from the bound RTV");
                    ASSERT_TRUE(mismatchMessage.find("RenderTargetFormats") != std::string::npos);
                }

                cl->IASetPrimitiveTopology(RHI::RHIPrimitiveTopology::TriangleList);

                RHI::RHIVertexBuffer* pRawBuffers[] = { vertexBuffer.get() };
                cl->IASetVertexBuffers(0, 1, pRawBuffers, 0);

                RHI::RHIViewport viewport = { 0.0f, 0.0f, (float)swapChain->GetWidth(), (float)swapChain->GetHeight(), 0.0f, 1.0f };
                cl->RSSetViewports(1, &viewport);

                RHI::RHIRect scissorRect = { 0, 0, (float)swapChain->GetWidth(), (float)swapChain->GetHeight() };
                cl->RSSetScissorRects(1, &scissorRect);

                cl->IASetIndexBuffer(indexBuffer.get(), RHI::RHIIndexFormat::Uint16, 0);
                cl->DrawIndexed(3, 0, 0);

                cl->EndRendering();

                RHI::BarrierDesc barrierToPresent = {};
                barrierToPresent.Type                        = RHI::ResourceBarrierType::Transition;
                barrierToPresent.ResourceType                = RHI::BarrierResourceType::Texture;
                barrierToPresent.Flags                       = RHI::ResourceBarrierFlags::None;
                barrierToPresent.Transition.pResource        = BackBufferTexture;
                barrierToPresent.Transition.Subresource      = 0;
                barrierToPresent.Transition.StateBefore      = RHI::RHIResourceState::RenderTarget;
                barrierToPresent.Transition.StateAfter       = RHI::RHIResourceState::Present;
                cl->ResourceBarrier(1, &barrierToPresent);

                cl->EndRecording();
            }
        };

        BuildAndRecordCommandLists();

        std::cout << "CommandList created successfully!" << std::endl;

        const auto StartTime = std::chrono::steady_clock::now();
        uint64_t FrameCount = 0;

        // PLFW drives the message pump; closing the window flips should-close and ends the loop.
        while (!plfwWindowShouldClose(window))
        {
            plfwPollEvents();

            // The window's size is already final here: plfwPollEvents dispatched the resize and the
            // callback filled SizeState. Rebuild before anything touches the swap chain and skip this
            // frame - drawing into the old back buffers would be a frame out of sync with the window,
            // and this is the one point in the loop where no image is held, so BeginFrame/EndFrame
            // stay balanced.
            if (SizeState.bPending)
            {
                SizeState.bPending = false;
                if (SizeState.Width > 0 && SizeState.Height > 0) // minimized: nothing to rebuild
                {
                    device->GetFrameCommandQueue()->WaitForGPU();
                    swapChain->Resize(SizeState.Width, SizeState.Height);
                    // The recorded lists still reference the old back buffer views and the old viewport.
                    BuildAndRecordCommandLists();
                }
                continue;
            }

            const auto ElapsedSeconds = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - StartTime).count();
            if (ElapsedSeconds >= 5) {
                std::cout << "5 seconds elapsed. Closing automatically..." << std::endl;
                break;
            }

            device->GetFrameCommandQueue()->BeginFrame();
            const uint32_t ImageIndex = swapChain->AcquireNextImage ();

            auto GQSCInfo = swapChain->GetGraphicsQueueRequirements();
            device->GetFrameCommandQueue()->SetGraphicsQueueRequirements(GQSCInfo.get());

            // The triangle was recorded once per back buffer at startup; this frame only submits it.
            device->GetFrameCommandQueue()->ExecuteCommandLists({ cmdLists[ImageIndex]});
            device->GetFrameCommandQueue()->Present();

            device->GetFrameCommandQueue()->EndFrame();
            ++FrameCount;
        }

        // With VSync off both backends should be submitting far past the refresh rate; a number close
        // to the panel refresh means the present path is still throttled (see P2-20 in the issue list).
        std::cout << "Rendered " << FrameCount << " frames in 5s (~" << (FrameCount / 5) << " fps)" << std::endl;

        // ========== WaitForGPU ==========
        device->GetFrameCommandQueue ()->WaitForGPU ();

        // Release RHI resources in dependency order and make sure the device is destroyed before
        // the PLFW window: under Linux/Wayland, vkDestroyDevice still touches the window system
        // connection, so destroying the window first would trigger a segmentation fault.
        cmdLists.clear();
        cmdPools.clear();
        mismatchedPSO.reset();
        graphicsPSO.reset();
        rootSignature.reset();
        vertexShader.reset();
        pixelShader.reset();
        indexBuffer.reset();
        vertexBuffer.reset();
        swapChain.reset();
        device.reset();
        compiler.reset();

        TestWindow::Destroy(window);
    }
    // cleanup subsystem
    Core::SubsystemControl::Uninstall();
}

int TestCount = 0;
RHI::RHIType AvailableRHIType = RHI::GetBestAvailableRHI();

void TestHelloTriangleVulkan()
{
    if (EnumHasAnyFlags(AvailableRHIType, RHI::RHIType::Vulkan)) {
        std::cout << "========== Running HelloTriangle Test with Vulkan ==========" << std::endl;
        RunHelloTriangleTest(RHI::RHIType::Vulkan);
        TestCount++;
    }
}

void TestHelloTriangleD3D12()
{
    if (EnumHasAnyFlags(AvailableRHIType, RHI::RHIType::D3D12)) {
        std::cout << "========== Running HelloTriangle Test with D3D12 ==========" << std::endl;
        RunHelloTriangleTest(RHI::RHIType::D3D12);
        TestCount++;
    }

    if (TestCount == 0) {
        std::cerr << "No suitable RHI found!" << std::endl;
    }
}

TEST_MAIN(TestHelloTriangleVulkan, TestHelloTriangleD3D12)