#include <Subsystem/Subsystem.h>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <windows.h>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <IO.h>

#include "../Common/TestFramework.h"

uint32_t x, y; // windows size 
bool ExeSetSize = false;

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_SIZE:
    {
        UINT width = LOWORD(lParam);
        UINT height = HIWORD(lParam);
        if (width > 0 && height > 0)
        {
            x = width;
            y = height;
            ExeSetSize = true;
        }
        return 0;
    }
    default:
        return DefWindowProc(hwnd, uMsg, wParam, lParam);
    }
}

std::wstring GetRHIWindowName(RHI::RHIType type)
{
    if (EnumHasAnyFlags(type, RHI::RHIType::None)) {
        return L"RHI None Window";
    }else if (EnumHasAnyFlags(type, RHI::RHIType::D3D12)) {
        return L"RHI D3D12 Window";
    }else if (EnumHasAnyFlags(type, RHI::RHIType::VulKan)) {
        return L"RHI Vulkan Window";
    }else if (EnumHasAnyFlags(type, RHI::RHIType::Unknown)) {
        return L"RHI Unknown Window";
    }else{
        return L"RHI Unknown Window";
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

        const wchar_t CLASS_NAME[] = L"RHIWindowClass";
        
        WNDCLASS wc = {0};
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = CLASS_NAME;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        
        RegisterClass(&wc);

        std::wstring windowName = GetRHIWindowName(type);
        
        HWND hwnd = CreateWindowEx(
            0, CLASS_NAME, windowName.c_str(), WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, 800, 600,
            nullptr, nullptr, GetModuleHandle(nullptr), nullptr
        );
        
        // Use a test assertion instead of the original return 1;
        EXPECT_TRUE(hwnd != nullptr);

        ShowWindow(hwnd, SW_SHOW);
        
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
        
        RHI::NativeWindowHandle windowHandle;
        windowHandle.hwnd = reinterpret_cast<uint64_t>(hwnd);
        windowHandle.hinstance = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));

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
        vbdesc.HeapType = RHI::BufferHeapType::Default;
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
        ibdesc.HeapType = RHI::BufferHeapType::Default;
        ibdesc.BindFlags = RHI::BufferBindFlag::IndexBuffer;
        std::shared_ptr<RHI::RHIIndexBuffer> indexBuffer = device->CreateBuffer(ibdesc);

        ASSERT_TRUE(indexBuffer != nullptr);
        std::cout << "IndexBuffer created successfully!" << std::endl;
        
        std::cout << "Shader compilation..." << std::endl;
        
        std::string exePath = IO::ToNarrowString(IO::AbsolutePath::Get().GetExecutableDirectory());
        std::string ShaderPath = exePath + "\\..\\..\\Tests\\TestHelloTriangle\\Shader";
        std::string vsshaderPath = ShaderPath + "\\testVS.hlsl"; 
        std::string psshaderPath = ShaderPath + "\\testPS.hlsl";
        
        RHI::ShaderCompileOptions vsOption{};
        vsOption.targetProfile = "vs_6_0";
        vsOption.debugInfo = true;
        vsOption.optimize = true;
        vsOption.entryPoint = "main";
        vsOption.includePaths.push_back(std::string(ShaderPath + "\\"));

        RHI::ShaderCompileOptions psOption{};
        psOption.targetProfile = "ps_6_0";
        psOption.debugInfo = true;
        psOption.optimize = true;
        psOption.entryPoint = "main";
        psOption.includePaths.push_back(std::string(ShaderPath + "\\"));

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

        std::vector<std::shared_ptr<RHI::RHICommandPool>> cmdPools (RHI_MULTI_BUFFERING);
        std::vector<std::shared_ptr<RHI::RHICommandList>> cmdLists (RHI_MULTI_BUFFERING);

        for (size_t i = 0; i < RHI_MULTI_BUFFERING; ++i)
        {
            cmdPools[i] = device->CreateCommandPool (RHI::RHICmdType::Graphics);
            cmdLists[i] = device->CreateCommandList (cmdPools[i]);
            ASSERT_TRUE (cmdLists[i] && cmdLists[i].get () != nullptr);
        }

        std::cout << "CommandList created successfully!" << std::endl;

        MSG msg = {};
        
        const auto StartTime = std::chrono::steady_clock::now();
        bool bShouldQuit = false;
        uint64_t FrameCount = 0;

        while (!bShouldQuit)
        {
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT) {
                    // When the previous backend window closed, WM_DESTROY -> PostQuitMessage would leave a WM_QUIT in the thread queue.
                    // If this window is still alive, ignore it (exit relies only on the timer below); only really exit if this window has been closed.
                    if (!IsWindow(hwnd)) {
                        bShouldQuit = true;
                        break;
                    }
                    continue;
                }
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            if (bShouldQuit) {
                break;
            }

            const auto ElapsedSeconds = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - StartTime).count();
            if (ElapsedSeconds >= 5) {
                std::cout << "5 seconds elapsed. Closing automatically..." << std::endl;
                break;
            }

            device->GetFrameCommandQueue()->BeginFrame();
            uint32_t ImageIndex = swapChain->AcquireNextImage ();
            device->GetFrameCommandQueue()->ResetCommandPoolMemory(cmdPools[ImageIndex].get ());
            auto GQSCInfo = swapChain->GetGraphicsQueueRequirements();
            device->GetFrameCommandQueue()->SetGraphicsQueueRequirements(GQSCInfo.get());

            cmdLists[ImageIndex]->BeginRecording ();
            RHI::RHITexture* BackBufferTexture = swapChain->GetBackBuffer(ImageIndex);

            RHI::BarrierDesc barrier = {};
            barrier.Type                        = RHI::ResourceBarrierType::Transition;
            barrier.ResourceType                = RHI::BarrierResourceType::Texture;
            barrier.Flags                       = RHI::ResourceBarrierFlags::None;
            barrier.Transition.pResource        = BackBufferTexture;
            barrier.Transition.Subresource      = 0;
            barrier.Transition.StateBefore      = RHI::RHIResourceState::Present;
            barrier.Transition.StateAfter       = RHI::RHIResourceState::RenderTarget;
            
            cmdLists[ImageIndex]->ResourceBarrier(1, &barrier);
            
            RHI::RHIRenderTargetView* pRTV = swapChain->GetRenderTargetView(ImageIndex);
            // Explicit rendering scope: the clear is part of the scope description now, so the
            // separate ClearRenderTargetView call is gone. Vulkan turns LoadOp::Clear into the
            // attachment loadOp, D3D12 turns it into a ClearRenderTargetView command.
            RHI::RHIRenderingDesc renderingDesc = {};
            renderingDesc.NumColorAttachments = 1;
            renderingDesc.ColorAttachments[0].pView = pRTV;
            renderingDesc.ColorAttachments[0].LoadOp = RHI::RHILoadOp::Clear;
            renderingDesc.ColorAttachments[0].StoreOp = RHI::RHIStoreOp::Store;
            renderingDesc.ColorAttachments[0].ClearColor[0] = 0.0f;
            renderingDesc.ColorAttachments[0].ClearColor[1] = 0.0f;
            renderingDesc.ColorAttachments[0].ClearColor[2] = 0.0f;
            renderingDesc.ColorAttachments[0].ClearColor[3] = 1.0f;
            cmdLists[ImageIndex]->BeginRendering(renderingDesc);
            
            cmdLists[ImageIndex]->SetGraphicsRootSignature(rootSignature.get());
            cmdLists[ImageIndex]->SetPipelineState(graphicsPSO.get(), RHI::PipelineStateType::Graphics);
            
            cmdLists[ImageIndex]->IASetPrimitiveTopology(RHI::RHIPrimitiveTopology::TriangleList);
            
            RHI::RHIVertexBuffer* pRawBuffers[] = {vertexBuffer.get()};
            cmdLists[ImageIndex]->IASetVertexBuffers(0, 1, pRawBuffers,0);

            uint32_t width = swapChain->GetWidth();
            uint32_t height = swapChain->GetHeight();

            RHI::RHIViewport viewport = {0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f};
            cmdLists[ImageIndex]->RSSetViewports(1, &viewport);

            RHI::RHIRect scissorRect = {0, 0, (float)width, (float)height};
            cmdLists[ImageIndex]->RSSetScissorRects(1, &scissorRect);

            cmdLists[ImageIndex]->IASetIndexBuffer(indexBuffer.get(), RHI::RHIIndexFormat::Uint16, 0);
            cmdLists[ImageIndex]->DrawIndexed(3, 0, 0);

            // Close the scope before the transition back to Present.
            cmdLists[ImageIndex]->EndRendering();

            RHI::BarrierDesc barrierToPresent = {};
            barrierToPresent.Type                        = RHI::ResourceBarrierType::Transition;
            barrierToPresent.ResourceType                = RHI::BarrierResourceType::Texture;
            barrierToPresent.Flags                       = RHI::ResourceBarrierFlags::None;
            barrierToPresent.Transition.pResource        = BackBufferTexture;
            barrierToPresent.Transition.Subresource      = 0;
            barrierToPresent.Transition.StateBefore      = RHI::RHIResourceState::RenderTarget;
            barrierToPresent.Transition.StateAfter       = RHI::RHIResourceState::Present;
            cmdLists[ImageIndex]->ResourceBarrier(1, &barrierToPresent);
            cmdLists[ImageIndex]->EndRecording();
            
            device->GetFrameCommandQueue()->ExecuteCommandLists({ cmdLists[ImageIndex]});
            device->GetFrameCommandQueue()->Present();

            device->GetFrameCommandQueue()->EndFrame();
            ++FrameCount;
            
            if (ExeSetSize) {
                ExeSetSize = false;
                device->GetFrameCommandQueue()->WaitForGPU();
                swapChain->Resize(x, y);
            }
        }

        // With VSync off both backends should be submitting far past the refresh rate; a number close
        // to the panel refresh means the present path is still throttled (see P2-20 in the issue list).
        std::cout << "Rendered " << FrameCount << " frames in 5s (~" << (FrameCount / 5) << " fps)" << std::endl;

        // ========== WaitForGPU ==========
        device->GetFrameCommandQueue ()->WaitForGPU ();

        // Close the window first and unregister the window class, so the next backend can recreate a window with the same class name
        if (hwnd) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        UnregisterClass(CLASS_NAME, GetModuleHandle(nullptr));
    }
    // cleanup subsystem
    Core::SubsystemControl::Uninstall();
}

int TestCount = 0;
RHI::RHIType AvailableRHIType = RHI::GetBestAvailableRHI();

void TestHelloTriangleVulkan()
{
    if (EnumHasAnyFlags(AvailableRHIType, RHI::RHIType::VulKan)) {
        std::cout << "========== Running HelloTriangle Test with Vulkan ==========" << std::endl;
        RunHelloTriangleTest(RHI::RHIType::VulKan);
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