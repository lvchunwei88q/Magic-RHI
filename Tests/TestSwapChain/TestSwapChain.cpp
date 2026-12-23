#include <Subsystem/Subsystem.h>
#include <iostream>
#include <string>
#include <CoreMinimal.h>
#include <RHI.hpp>
#include <IO.h>
#include <chrono>
#include <thread>

#include "../Common/TestFramework.h"
#include "../Common/TestWindow.h"

void RunTestDeviceAndSwapChain(RHI::RHIType rhiType, const std::string& windowTitle)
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

        TestWindow::SizeState SizeState;
        PLFWwindow* window = TestWindow::Create(800, 600, windowTitle, SizeState);
        ASSERT_TRUE(window != nullptr);

        // The RHI still takes the native handle; PLFW owns the window and its message pump.
        RHI::NativeWindowHandle windowHandle = TestWindow::GetNativeHandle(window);
        ASSERT_TRUE(windowHandle.Window != 0);

        RHIAPILoader* loader = RHIModule::GetRHILoader();
        ASSERT_TRUE(loader->Load(rhiType));

        auto device = loader->CreateDevice();
        ASSERT_TRUE(device && device->Initialize() && device->IsValid());

        RHI::SwapChainDesc swapChainDesc = {};
        swapChainDesc.WindowHandle = windowHandle;
        swapChainDesc.Width = 800;
        swapChainDesc.Height = 600;
        swapChainDesc.VSync = false;

        auto swapChain = loader->CreateSwapChain();
        ASSERT_TRUE(swapChain && swapChain->Initialize(device.get(), swapChainDesc) && swapChain->IsValid());

        // One pool and one list per swap chain image. The count comes from the swap chain, because
        // Vulkan may hand back more images than we asked for while D3D12 is fixed at BufferCount.
        const uint32_t BackBufferCount = swapChain->GetBackBufferCount();
        std::vector<std::shared_ptr<RHI::RHICommandPool>> cmdPools (BackBufferCount);
        std::vector<std::shared_ptr<RHI::RHICommandList>> cmdLists (BackBufferCount);

        for (uint32_t i = 0; i < BackBufferCount; ++i)
        {
            cmdPools[i] = device->CreateCommandPool (RHI::RHICmdType::Graphics);
            cmdLists[i] = device->CreateCommandList (cmdPools[i]);
            ASSERT_TRUE (cmdLists[i] && cmdLists[i].get () != nullptr);
        }

        bool bCheckedBackBufferLoad = false;
        bool bCheckedClearOutsideScope = false;
        auto startTime = std::chrono::steady_clock::now();

        // PLFW drives the message pump; closing the window flips should-close and ends the loop.
        while (!plfwWindowShouldClose(window)){
            plfwPollEvents();

            // The window's size is already final at this point: plfwPollEvents dispatched the resize
            // and the callback filled SizeState. Rebuild before anything touches the swap chain, then
            // skip this frame - drawing into the old back buffers would be a frame out of sync with
            // the window. This is also the only place the rebuild may happen: no image is acquired
            // yet, so there is nothing to release, and BeginFrame/EndFrame stay balanced.
            if (SizeState.bPending)
            {
                SizeState.bPending = false;
                if (SizeState.Width > 0 && SizeState.Height > 0) // minimized: nothing to rebuild
                {
                    device->GetFrameCommandQueue()->WaitForGPU();
                    swapChain->Resize(SizeState.Width, SizeState.Height);
                }
                continue;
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
            //ASSERT_TRUE(ImageIndex < cmdPools.size(), "AcquireNextImage returned an index outside the back buffer range");
            device->GetFrameCommandQueue()->ResetCommandPoolMemory(cmdPools[ImageIndex].get ());
            auto GQSCInfo = swapChain->GetGraphicsQueueRequirements();
            device->GetFrameCommandQueue()->SetGraphicsQueueRequirements(GQSCInfo.get());

            cmdLists[ImageIndex]->BeginRecording ();
                RHI::RHITexture* backBuffer = swapChain->GetBackBuffer(ImageIndex);

                RHI::BarrierDesc barrier = {};
                barrier.Type = RHI::ResourceBarrierType::Transition;
                barrier.ResourceType = RHI::BarrierResourceType::Texture;
                barrier.Transition.pResource = backBuffer;
                barrier.Transition.StateBefore = RHI::RHIResourceState::Undefined;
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
        }

        // Cleanup: wait for the GPU, then release the command lists, command pools, swap chain and
        // device in dependency order. The device must be destroyed before the PLFW window so the
        // Vulkan driver does not touch a released window system connection during shutdown.
        device->GetFrameCommandQueue()->WaitForGPU();
        cmdLists.clear();
        cmdPools.clear();
        swapChain.reset();
        device.reset();

        TestWindow::Destroy(window);
    }
    Core::SubsystemControl::Uninstall();

    // Wait a moment before exiting to make sure the OS has finished its asynchronous cleanup.
    std::this_thread::sleep_for(std::chrono::milliseconds(10)); 
}

int testCount = 0;
RHI::RHIType type = RHI::GetBestAvailableRHI();
void TestDeviceAndSwapChainVulkan()
{
    if (EnumHasAnyFlags (type, RHI::RHIType::VulKan)) {
        std::cout << "Running SwapChain Test with Vulkan..." << std::endl;
        RunTestDeviceAndSwapChain (RHI::RHIType::VulKan, "Vulkan SwapChain Test");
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
        RunTestDeviceAndSwapChain(RHI::RHIType::D3D12, "D3D12 SwapChain Test");
        testCount++;
    }
    
    if (testCount == 0) {
        std::cerr << "No suitable RHI found!" << std::endl;
    }
}

TEST_MAIN(TestDeviceAndSwapChainVulkan,TestDeviceAndSwapChainD3D12)