#include <cstdint>
#include <iostream>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <Subsystem/Subsystem.h>

#include "../Common/TestFramework.h"

namespace
{
    void RunTextureCreate(RHI::RHIType backend)
    {
        auto* loader = RHIModule::GetRHILoader();
        ASSERT_TRUE(loader && loader->Load(backend));
        auto device = loader->CreateDevice();
        ASSERT_TRUE(device && device->Initialize() && device->IsValid());

        // Graphics work goes through the frame queue: D3D12 keeps its graphics queue private to
        // that accessor and leaves GetBasicCommandQueue(Graphics) null.
        auto* queue = device->GetFrameCommandQueue();
        auto pool = device->CreateCommandPool(RHI::RHICmdType::Graphics);
        ASSERT_TRUE(queue && pool);
        auto list = device->CreateCommandList(pool);
        ASSERT_TRUE(list);

        // ---------------------------------------------------------------- color target
        RHI::TextureDesc colorDesc{};
        colorDesc.Format        = RHI::RHITextureFormat::R8G8B8A8_UNORM;
        colorDesc.Width         = 256;
        colorDesc.Height        = 256;
        colorDesc.Depth         = 1;
        colorDesc.MipLevels     = 1;
        colorDesc.ArrayLayers   = 1;
        colorDesc.SampleCount   = 1;
        colorDesc.Usage         = RHI::TextureUsage::ShaderResource | RHI::TextureUsage::RenderTarget
                                | RHI::TextureUsage::CopySource;
        colorDesc.InitialState  = RHI::RHIResourceState::RenderTarget;

        auto colorTexture = device->CreateTexture(colorDesc);
        ASSERT_TRUE(colorTexture, "color texture creation");

        EXPECT_EQ(colorTexture->GetWidth(), 256u);
        EXPECT_EQ(colorTexture->GetHeight(), 256u);
        EXPECT_EQ(colorTexture->GetDepth(), 1u);
        EXPECT_EQ(colorTexture->GetMipLevels(), 1u);
        EXPECT_EQ(colorTexture->GetArrayLayers(), 1u);
        EXPECT_TRUE(colorTexture->GetFormat() == RHI::RHITextureFormat::R8G8B8A8_UNORM);
        EXPECT_TRUE(colorTexture->GetSize() == 256ull * 256ull * 4ull, "RGBA8 size must be width * height * 4");

        // The same transition is valid on both backends: D3D12 created the resource in
        // RENDER_TARGET, and Vulkan created it in UNDEFINED and lets the first barrier start there.
        RHI::BarrierDesc colorBarrier{};
        colorBarrier.Type                       = RHI::ResourceBarrierType::Transition;
        colorBarrier.ResourceType               = RHI::BarrierResourceType::Texture;
        colorBarrier.Transition.pResource       = colorTexture.get();
        colorBarrier.Transition.Subresource     = UINT32_MAX;
        colorBarrier.Transition.StateBefore     = RHI::RHIResourceState::RenderTarget;
        colorBarrier.Transition.StateAfter      = RHI::RHIResourceState::PixelShaderResource;

        // ---------------------------------------------------------------- depth texture
        RHI::TextureDesc depthDesc{};
        depthDesc.Format        = RHI::RHITextureFormat::D32_FLOAT;
        depthDesc.Width         = 256;
        depthDesc.Height        = 256;
        depthDesc.Depth         = 1;
        depthDesc.MipLevels     = 1;
        depthDesc.ArrayLayers   = 1;
        depthDesc.SampleCount   = 1;
        depthDesc.Usage         = RHI::TextureUsage::DepthStencil | RHI::TextureUsage::ShaderResource;
        depthDesc.InitialState  = RHI::RHIResourceState::DepthWrite;

        auto depthTexture = device->CreateTexture(depthDesc);
        ASSERT_TRUE(depthTexture, "depth texture creation");

        EXPECT_EQ(depthTexture->GetWidth(), 256u);
        EXPECT_EQ(depthTexture->GetHeight(), 256u);
        EXPECT_TRUE(depthTexture->GetSize() == 256ull * 256ull * 4ull, "D32_FLOAT size must be width * height * 4");

        // Offscreen attachment views: the RTV/DSV take their extent from the texture and own the
        // backend view resource (D3D12 descriptor slot / Vulkan VkImageView) until deleted.
        RHI::TextureViewDesc rtvViewDesc{};
        rtvViewDesc.ViewType = RHI::TextureViewType::Texture2D;
        rtvViewDesc.Aspect = RHI::RHIImageAspect::Color;
        auto colorRtv = device->CreateRenderTargetView(colorTexture.get(), rtvViewDesc);
        ASSERT_TRUE(colorRtv, "color RTV creation");
        EXPECT_EQ(colorRtv->GetWidth(), 256u);
        EXPECT_EQ(colorRtv->GetHeight(), 256u);
        EXPECT_TRUE(colorRtv->GetFormat() == RHI::RHITextureFormat::R8G8B8A8_UNORM);
        EXPECT_TRUE(colorRtv->GetAspect() == RHI::RHIImageAspect::Color);

        RHI::TextureViewDesc dsvViewDesc{};
        dsvViewDesc.ViewType = RHI::TextureViewType::Texture2D;
        dsvViewDesc.Aspect = RHI::RHIImageAspect::Depth;
        auto depthDsv = device->CreateDepthStencilView(depthTexture.get(), dsvViewDesc);
        ASSERT_TRUE(depthDsv, "depth DSV creation");
        EXPECT_EQ(depthDsv->GetWidth(), 256u);
        EXPECT_EQ(depthDsv->GetHeight(), 256u);
        EXPECT_TRUE(depthDsv->GetFormat() == RHI::RHITextureFormat::D32_FLOAT);
        EXPECT_TRUE(depthDsv->GetAspect() == RHI::RHIImageAspect::Depth);

        device->DeleteRenderTargetView(colorRtv);
        device->DeleteDepthStencilView(depthDsv);
        EXPECT_FALSE(colorRtv);
        EXPECT_FALSE(depthDsv);

        // D32_FLOAT has no stencil aspect; this barrier only stays valid if the backend derives
        // the aspect from the format instead of assuming DEPTH|STENCIL.
        RHI::BarrierDesc depthBarrier{};
        depthBarrier.Type                       = RHI::ResourceBarrierType::Transition;
        depthBarrier.ResourceType               = RHI::BarrierResourceType::Texture;
        depthBarrier.Transition.pResource       = depthTexture.get();
        depthBarrier.Transition.Subresource     = UINT32_MAX;
        depthBarrier.Transition.StateBefore     = RHI::RHIResourceState::DepthWrite;
        depthBarrier.Transition.StateAfter      = RHI::RHIResourceState::DepthRead;

        queue->BeginFrame();

        list->BeginRecording();
        list->ResourceBarrier(1, &colorBarrier);
        list->ResourceBarrier(1, &depthBarrier);
        list->EndRecording();
        queue->ExecuteCommandLists({list});
        queue->WaitForGPU();

        queue->EndFrame();

        // ---------------------------------------------------------------- rejected descriptions
        ExpectingToThrow<std::exception>([&] {
            RHI::TextureDesc bad = colorDesc;
            bad.Usage = RHI::TextureUsage::None;
            (void)device->CreateTexture(bad);
        });

        ExpectingToThrow<std::exception>([&] {
            RHI::TextureDesc bad = colorDesc;
            bad.Format = RHI::RHITextureFormat::D32_FLOAT;   // depth format as a color target
            bad.Usage = RHI::TextureUsage::RenderTarget;
            bad.InitialState = RHI::RHIResourceState::RenderTarget;
            (void)device->CreateTexture(bad);
        });

        ExpectingToThrow<std::exception>([&] {
            RHI::TextureDesc bad = colorDesc;
            bad.Usage = RHI::TextureUsage::DepthStencil;      // color format as a depth attachment
            bad.InitialState = RHI::RHIResourceState::DepthWrite;
            (void)device->CreateTexture(bad);
        });

        ExpectingToThrow<std::exception>([&] {
            RHI::TextureDesc bad = colorDesc;
            bad.Width = 0;
            (void)device->CreateTexture(bad);
        });

        ExpectingToThrow<std::exception>([&] {
            RHI::TextureDesc bad = colorDesc;
            bad.MipLevels = 12;                                // 256x256 holds 9 levels
            (void)device->CreateTexture(bad);
        });

        device->DeleteTexture(colorTexture);
        device->DeleteTexture(depthTexture);
        EXPECT_FALSE(colorTexture);
        EXPECT_FALSE(depthTexture);
    }

    void TestTextureCreate()
    {
        Core::SubsystemControl::Init();
        Core::ErrorCapture::RegisterCaptureFunction([](const std::string& message) {
            std::cerr << message << '\n';
            ++GetFailedCount();
        });
        const auto available = RHI::GetBestAvailableRHI();
        bool tested = false;
        for (auto backend : {RHI::RHIType::D3D12, RHI::RHIType::Vulkan})
        {
            if (EnumHasAnyFlags(available, backend))
            {
                std::cout << "Texture create: " << RHITypeToString(backend) << '\n';
                RunTextureCreate(backend);
                if (auto* loader = RHIModule::GetRHILoader())
                    loader->Unload();
                tested = true;
            }
        }
        EXPECT_TRUE(tested);
        Core::SubsystemControl::Uninstall();
    }
}

TEST_MAIN(TestTextureCreate)