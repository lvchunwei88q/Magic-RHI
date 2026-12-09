#include <Subsystem/Subsystem.h>
#include <iostream>
#include <windows.h>
#include <CoreMinimal.h>
#include <RHI.hpp>
#include <IO.h>
#include <chrono>
#include "../Common/TestFramework.h"

uint32_t x, y;
bool ExeSetSize = false;

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_DESTROY: return 0;
    case WM_SIZE:
    {
        UINT width = LOWORD(lParam);
        UINT height = HIWORD(lParam);
        if (width > 0 && height > 0) { x = width; y = height; ExeSetSize = true; }
        return 0;
    }
    default: return DefWindowProc(hwnd, uMsg, wParam, lParam);
    }
}

void RunTestDeviceAndSwapChain(RHI::RHIType rhiType,const std::wstring& windowTitle)
{
    Core::SubsystemControl::Init();
    {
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

        std::wstring windowName = L"RHIWindowClass_" + windowTitle;
        WNDCLASS wc = {0};
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.lpszClassName = windowName.c_str();
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClass(&wc);

        HWND hwnd = CreateWindowEx(0, windowName.c_str(), windowTitle.c_str(), WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
        ASSERT_TRUE(hwnd != nullptr);
        ShowWindow(hwnd, SW_SHOW);

        RHIAPILoader* loader = RHIModule::GetRHILoader();
        ASSERT_TRUE(loader->Load(rhiType));

        auto device = loader->CreateDevice();
        ASSERT_TRUE(device && device->Initialize() && device->IsValid());
        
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

        std::vector<std::shared_ptr<RHI::RHICommandPool>> cmdPools (RHI_MULTI_BUFFERING);
        std::vector<std::shared_ptr<RHI::RHICommandList>> cmdLists (RHI_MULTI_BUFFERING);

        for (size_t i = 0; i < RHI_MULTI_BUFFERING; ++i)
        {
            cmdPools[i] = device->CreateCommandPool (RHI::RHICmdType::Graphics);
            cmdLists[i] = device->CreateCommandList (cmdPools[i]);
            ASSERT_TRUE (cmdLists[i] && cmdLists[i].get () != nullptr);
        }

        MSG msg = {};
        auto startTime = std::chrono::steady_clock::now();

        bool bCheckedBackBufferLoad = false;
        bool bCheckedClearOutsideScope = false;
        while (true){
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }


            auto currentTime = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(currentTime - startTime).count();
            if (elapsed >= 5) 
            {
                std::cout << "5 seconds elapsed. Closing automatically..." << std::endl;
                break; // break the loop after 5 seconds
            }

            device->GetFrameCommandQueue()->BeginFrame();
            uint32_t ImageIndex = swapChain->AcquireNextImage();
            device->GetFrameCommandQueue()->ResetCommandPoolMemory(cmdPools[ImageIndex].get ());
            auto GQSCInfo = swapChain->GetGraphicsQueueRequirements();
            device->GetFrameCommandQueue()->SetGraphicsQueueRequirements(GQSCInfo.get());

            cmdLists[ImageIndex]->BeginRecording ();
                RHI::RHITexture* backBuffer = swapChain->GetBackBuffer(ImageIndex);

                RHI::BarrierDesc barrier = {};
                barrier.Type = RHI::ResourceBarrierType::Transition;
                barrier.ResourceType = RHI::BarrierResourceType::Texture;
                barrier.Transition.pResource = backBuffer;
                barrier.Transition.StateBefore = RHI::RHIResourceState::Present;
                barrier.Transition.StateAfter = RHI::RHIResourceState::RenderTarget;
                cmdLists[ImageIndex]->ResourceBarrier(1, &barrier);

                    RHI::RHIRenderTargetView* pRTV = swapChain->GetRenderTargetView(ImageIndex);

                    // Negative case, once: a back buffer's contents are undefined after acquire, so
                    // LoadOp::Load must be rejected instead of quietly differing between backends.
                    //static bool bCheckedBackBufferLoad = false;
                    if (!bCheckedBackBufferLoad)
                    {
                        bCheckedBackBufferLoad = true;

                        RHI::RHIRenderingDesc badDesc = {};
                        badDesc.NumColorAttachments = 1;
                        badDesc.ColorAttachments[0].pView = pRTV;
                        badDesc.ColorAttachments[0].LoadOp = RHI::RHILoadOp::Load;

                        bool bThrew = false;
                        std::string thrownMessage;
                        try
                        {
                            cmdLists[ImageIndex]->BeginRendering(badDesc);
                        }
                        catch (const std::exception& e)
                        {
                            bThrew = true;
                            thrownMessage = e.what();
                        }

                        ASSERT_TRUE(bThrew);
                        ASSERT_TRUE(thrownMessage.find("swap chain back buffer") != std::string::npos);
                        std::cout << "Back buffer LoadOp::Load rejected: " << thrownMessage << std::endl;
                    }

                    // Negative case, once: a clear may only target an attachment of the scope that is
                    // open right now. D3D12 could clear a bound RTV at any time, but the contract is
                    // shared with Vulkan, where vkCmdClearAttachments has no meaning outside a scope.
                    if (!bCheckedClearOutsideScope)
                    {
                        bCheckedClearOutsideScope = true;

                        const float outsideScopeColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
                        bool bThrew = false;
                        std::string thrownMessage;
                        try
                        {
                            cmdLists[ImageIndex]->ClearRenderTargetView(pRTV, outsideScopeColor);
                        }
                        catch (const std::exception& e)
                        {
                            bThrew = true;
                            thrownMessage = e.what();
                        }

                        ASSERT_TRUE(bThrew);
                        ASSERT_TRUE(thrownMessage.find("open rendering scope") != std::string::npos);
                        std::cout << "Clear outside the rendering scope rejected: " << thrownMessage << std::endl;

                        bool bDepthThrew = false;
                        std::string depthThrownMessage;
                        try
                        {
                            cmdLists[ImageIndex]->ClearDepthStencilView(nullptr, RHI::RHIClearFlags::Depth, 1.0f, 0);
                        }
                        catch (const std::exception& e)
                        {
                            bDepthThrew = true;
                            depthThrownMessage = e.what();
                        }

                        ASSERT_TRUE(bDepthThrew);
                        ASSERT_TRUE(depthThrownMessage.find("Depth stencil view is null") != std::string::npos);
                        std::cout << "Depth clear rejected: " << depthThrownMessage << std::endl;
                    }

                    // Explicit rendering scope; the grey clear rides on LoadOp::Clear.
                    RHI::RHIRenderingDesc renderingDesc = {};
                    renderingDesc.NumColorAttachments = 1;
                    renderingDesc.ColorAttachments[0].pView = pRTV;
                    renderingDesc.ColorAttachments[0].LoadOp = RHI::RHILoadOp::Clear;
                    renderingDesc.ColorAttachments[0].StoreOp = RHI::RHIStoreOp::Store;
                    renderingDesc.ColorAttachments[0].ClearColor[0] = 0.2f; // 灰色
                    renderingDesc.ColorAttachments[0].ClearColor[1] = 0.2f;
                    renderingDesc.ColorAttachments[0].ClearColor[2] = 0.2f;
                    renderingDesc.ColorAttachments[0].ClearColor[3] = 1.0f;
                    cmdLists[ImageIndex]->BeginRendering(renderingDesc);

                    /////////////////////////////////////////////// More rendering commands can be added here ///////////////////////////////////////////////

                    cmdLists[ImageIndex]->EndRendering();

                barrier.Transition.StateBefore = RHI::RHIResourceState::RenderTarget;
                barrier.Transition.StateAfter = RHI::RHIResourceState::Present;
                cmdLists[ImageIndex]->ResourceBarrier(1, &barrier);
            cmdLists[ImageIndex]->EndRecording();

            device->GetFrameCommandQueue()->ExecuteCommandLists({ cmdLists[ImageIndex] });
            device->GetFrameCommandQueue()->Present();

            device->GetFrameCommandQueue()->EndFrame();

            if (ExeSetSize) 
            { 
                ExeSetSize = false;
                device->GetFrameCommandQueue()->WaitForGPU();
                swapChain->Resize(x, y);
            }
        }

        // Cleanup
        if (hwnd) {
            device->GetFrameCommandQueue()->WaitForGPU();
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        UnregisterClass(windowName.c_str(), GetModuleHandle(nullptr));
    }
    Core::SubsystemControl::Uninstall();

    // Wait a moment before exiting to make sure Windows has finished its asynchronous cleanup.
    Sleep(10); 
}

int testCount = 0;
RHI::RHIType type = RHI::GetBestAvailableRHI();
void TestDeviceAndSwapChainVulkan()
{
    if (EnumHasAnyFlags (type, RHI::RHIType::VulKan)) {
        std::cout << "Running SwapChain Test with Vulkan..." << std::endl;
        RunTestDeviceAndSwapChain (RHI::RHIType::VulKan, L"Vulkan SwapChain Test");
        testCount++;
    }

    if (testCount == 0) {
        std::cerr << "No suitable RHI found!" << std::endl;
    }
}

void TestDeviceAndSwapChainD3D12()
{
    if(EnumHasAnyFlags(type, RHI::RHIType::D3D12)) {
        std::cout << "Running SwapChain Test with D3D12..." << std::endl;
        RunTestDeviceAndSwapChain(RHI::RHIType::D3D12, L"D3D12 SwapChain Test");
        testCount++;
    }
    
    if (testCount == 0) {
        std::cerr << "No suitable RHI found!" << std::endl;
    }
}

TEST_MAIN(TestDeviceAndSwapChainVulkan,TestDeviceAndSwapChainD3D12)