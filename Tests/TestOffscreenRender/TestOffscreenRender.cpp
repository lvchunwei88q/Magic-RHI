#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <Subsystem/Subsystem.h>

#include "../Common/TestFramework.h"
#include "../Common/TestPaths.h"

namespace
{
    struct Vertex
    {
        float Position[4];
        float Color[4];
    };

    void RunOffscreenRender(RHI::RHIType backend)
    {
        auto* loader = RHIModule::GetRHILoader();
        ASSERT_TRUE(loader && loader->Load(backend));
        auto device = loader->CreateDevice();
        ASSERT_TRUE(device && device->Initialize() && device->IsValid());

        auto* queue = device->GetFrameCommandQueue();
        auto pool = device->CreateCommandPool(RHI::RHICmdType::Graphics);
        ASSERT_TRUE(queue && pool);
        auto list = device->CreateCommandList(pool);
        ASSERT_TRUE(list);

        constexpr uint32_t Width = 128;
        constexpr uint32_t Height = 128;

        RHI::TextureDesc colorDesc{};
        colorDesc.Format = RHI::RHITextureFormat::R8G8B8A8_UNORM;
        colorDesc.Width = Width;
        colorDesc.Height = Height;
        colorDesc.Depth = 1;
        colorDesc.MipLevels = 1;
        colorDesc.ArrayLayers = 1;
        colorDesc.SampleCount = 1;
        colorDesc.Usage = RHI::TextureUsage::ShaderResource | RHI::TextureUsage::RenderTarget;
        colorDesc.InitialState = RHI::RHIResourceState::RenderTarget;
        auto colorTexture = device->CreateTexture(colorDesc);
        ASSERT_TRUE(colorTexture, "offscreen color texture creation");

        RHI::TextureDesc depthDesc{};
        depthDesc.Format = RHI::RHITextureFormat::D32_FLOAT;
        depthDesc.Width = Width;
        depthDesc.Height = Height;
        depthDesc.Depth = 1;
        depthDesc.MipLevels = 1;
        depthDesc.ArrayLayers = 1;
        depthDesc.SampleCount = 1;
        depthDesc.Usage = RHI::TextureUsage::DepthStencil | RHI::TextureUsage::ShaderResource;
        depthDesc.InitialState = RHI::RHIResourceState::DepthWrite;
        auto depthTexture = device->CreateTexture(depthDesc);
        ASSERT_TRUE(depthTexture, "offscreen depth texture creation");

        RHI::TextureViewDesc rtvViewDesc{};
        rtvViewDesc.ViewType = RHI::TextureViewType::Texture2D;
        rtvViewDesc.Aspect = RHI::RHIImageAspect::Color;
        auto colorRtv = device->CreateRenderTargetView(colorTexture.get(), rtvViewDesc);
        ASSERT_TRUE(colorRtv, "offscreen color RTV creation");
        EXPECT_TRUE(colorRtv->GetFormat() == RHI::RHITextureFormat::R8G8B8A8_UNORM);

        RHI::TextureViewDesc dsvViewDesc{};
        dsvViewDesc.ViewType = RHI::TextureViewType::Texture2D;
        dsvViewDesc.Aspect = RHI::RHIImageAspect::Depth;
        auto depthDsv = device->CreateDepthStencilView(depthTexture.get(), dsvViewDesc);
        ASSERT_TRUE(depthDsv, "offscreen depth DSV creation");
        EXPECT_TRUE(depthDsv->GetFormat() == RHI::RHITextureFormat::D32_FLOAT);

        Vertex vertices[] = {
            { {  0.0f,  0.5f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
            { {  0.5f, -0.5f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
            { { -0.5f, -0.5f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } }
        };

        RHI::BufferDesc vbDesc{};
        vbDesc.SizeInBytes = sizeof(vertices);
        vbDesc.Stride = sizeof(Vertex);
        vbDesc.InitialData = vertices;
        vbDesc.MemoryType = RHI::RHIMemoryHeapType::Default;
        vbDesc.BindFlags = RHI::BufferBindFlag::VertexBuffer;
        auto vertexBuffer = device->CreateBuffer(vbDesc);
        ASSERT_TRUE(vertexBuffer != nullptr, "offscreen vertex buffer creation");

        uint16_t indices[3] = { 0, 1, 2 };
        RHI::BufferDesc ibDesc{};
        ibDesc.SizeInBytes = sizeof(indices);
        ibDesc.Stride = sizeof(uint16_t);
        ibDesc.InitialData = indices;
        ibDesc.MemoryType = RHI::RHIMemoryHeapType::Default;
        ibDesc.BindFlags = RHI::BufferBindFlag::IndexBuffer;
        auto indexBuffer = device->CreateBuffer(ibDesc);
        ASSERT_TRUE(indexBuffer != nullptr, "offscreen index buffer creation");

        std::vector<RHI::InputElementDesc> inputLayout = {
            { "POSITION", 0, RHI::RHITextureFormat::R32G32B32A32_FLOAT, 0,
              RHI::InputElementDesc::APPEND_ALIGNED_ELEMENT, RHI::InputClassification::PerVertexData, 0 },
            { "COLOR", 0, RHI::RHITextureFormat::R32G32B32A32_FLOAT, 0,
              RHI::InputElementDesc::APPEND_ALIGNED_ELEMENT, RHI::InputClassification::PerVertexData, 0 },
        };

        auto compiler = RHIModule::CreateShaderCompiler();
        ASSERT_TRUE(compiler != nullptr, "offscreen shader compiler creation");

        const TestPaths::path ShaderDir = TestPaths::ShaderDirectory("TestOffscreenRender");
        RHI::ShaderCompileOptions vsOptions{};
        vsOptions.targetProfile = "vs_6_0";
        vsOptions.entryPoint = "main";
        vsOptions.includePaths.push_back(TestPaths::WithTrailingSeparator(ShaderDir.string()));

        RHI::ShaderCompileOptions psOptions = vsOptions;
        psOptions.targetProfile = "ps_6_0";

        RHI::ShaderBuildRequest vsRequest{};
        vsRequest.options = vsOptions;
        vsRequest.source.sourceType = RHI::ShaderCompileSource::SourceType::SourcePath;
        vsRequest.source.sourceDescription = (ShaderDir / "testVS.hlsl").string();
        vsRequest.source.postProcessArgs = std::make_shared<RHI::VertexShaderPostProcessArgs>(inputLayout);
        RHI::ShaderBuildOutput vsOutput = compiler->BuildShaderArtifacts(vsRequest);

        RHI::ShaderBuildRequest psRequest{};
        psRequest.options = psOptions;
        psRequest.source.sourceType = RHI::ShaderCompileSource::SourceType::SourcePath;
        psRequest.source.sourceDescription = (ShaderDir / "testPS.hlsl").string();
        psRequest.generateReflection = true;
        RHI::ShaderBuildOutput psOutput = compiler->BuildShaderArtifacts(psRequest);

        ASSERT_TRUE(vsOutput.result.success && psOutput.result.success,
            "offscreen shader compilation");
        auto vertexShader = device->CreateVertexShader(vsOutput.shaderDesc);
        auto pixelShader = device->CreatePixelShader(psOutput.shaderDesc);
        ASSERT_TRUE(vertexShader && pixelShader, "offscreen shader creation");

        RHI::RootSignatureDesc rootDesc{};
        rootDesc.Flags = RHI::RootSignatureFlags::AllowInputAssemblerInputLayout;
        auto rootSignature = device->CreateRootSignature(rootDesc);
        ASSERT_TRUE(rootSignature && rootSignature->IsValid(), "offscreen root signature creation");

        RHI::GraphicsPipelineStateDesc psoDesc{};
        psoDesc.pRootSignature = rootSignature.get();
        psoDesc.pInputElementDesc = inputLayout.data();
        psoDesc.NumInputElements = static_cast<uint32_t>(inputLayout.size());
        psoDesc.pVertexShader = vertexShader.get();
        psoDesc.pPixelShader = pixelShader.get();
        psoDesc.NumRenderTargets = 1;
        psoDesc.RenderTargetFormats[0] = RHI::RHITextureFormat::R8G8B8A8_UNORM;
        psoDesc.DepthStencilFormat = RHI::RHITextureFormat::D32_FLOAT;
        psoDesc.DepthStencilState.DepthEnable = true;
        psoDesc.DepthStencilState.DepthWriteEnable = true;
        auto offscreenPSO = device->CreateGraphicsPipelineState(psoDesc);
        ASSERT_TRUE(offscreenPSO && offscreenPSO->IsValid(), "offscreen graphics PSO creation");

        RHI::RHIRenderingDesc renderingDesc{};
        renderingDesc.NumColorAttachments = 1;
        renderingDesc.ColorAttachments[0].pView = colorRtv.get();
        renderingDesc.ColorAttachments[0].LoadOp = RHI::RHILoadOp::Clear;
        renderingDesc.ColorAttachments[0].StoreOp = RHI::RHIStoreOp::Store;
        renderingDesc.ColorAttachments[0].ClearColor[0] = 0.25f;
        renderingDesc.ColorAttachments[0].ClearColor[1] = 0.50f;
        renderingDesc.ColorAttachments[0].ClearColor[2] = 0.75f;
        renderingDesc.ColorAttachments[0].ClearColor[3] = 1.0f;
        renderingDesc.DepthStencil.pView = depthDsv.get();
        renderingDesc.DepthStencil.DepthLoadOp = RHI::RHILoadOp::Clear;
        renderingDesc.DepthStencil.DepthStoreOp = RHI::RHIStoreOp::Store;
        renderingDesc.DepthStencil.ClearDepth = 1.0f;
        renderingDesc.DepthStencil.HasStencil = false;

        queue->BeginFrame();
        list->BeginRecording();

        list->BeginRendering(renderingDesc);
        list->SetGraphicsRootSignature(rootSignature.get());
        list->SetPipelineState(offscreenPSO.get(), RHI::PipelineStateType::Graphics);

        const float clearColor[4] = { 0.25f, 0.50f, 0.75f, 1.0f };
        list->ClearRenderTargetView(colorRtv.get(), clearColor);
        list->ClearDepthStencilView(depthDsv.get(), RHI::RHIClearFlags::Depth, 1.0f, 0);

        RHI::RHIViewport viewport = { 0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height), 0.0f, 1.0f };
        RHI::RHIRect scissorRect = { 0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height) };
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissorRect);

        list->IASetPrimitiveTopology(RHI::RHIPrimitiveTopology::TriangleList);
        RHI::RHIVertexBuffer* rawBuffers[] = { vertexBuffer.get() };
        list->IASetVertexBuffers(0, 1, rawBuffers, 0);
        list->IASetIndexBuffer(indexBuffer.get(), RHI::RHIIndexFormat::Uint16, 0);
        list->DrawIndexed(3, 0, 0);

        list->EndRendering();

        RHI::BarrierDesc colorBarrier{};
        colorBarrier.Type = RHI::ResourceBarrierType::Transition;
        colorBarrier.ResourceType = RHI::BarrierResourceType::Texture;
        colorBarrier.Transition.pResource = colorTexture.get();
        colorBarrier.Transition.Subresource = UINT32_MAX;
        colorBarrier.Transition.StateBefore = RHI::RHIResourceState::RenderTarget;
        colorBarrier.Transition.StateAfter = RHI::RHIResourceState::PixelShaderResource;

        RHI::BarrierDesc depthBarrier{};
        depthBarrier.Type = RHI::ResourceBarrierType::Transition;
        depthBarrier.ResourceType = RHI::BarrierResourceType::Texture;
        depthBarrier.Transition.pResource = depthTexture.get();
        depthBarrier.Transition.Subresource = UINT32_MAX;
        depthBarrier.Transition.StateBefore = RHI::RHIResourceState::DepthWrite;
        depthBarrier.Transition.StateAfter = RHI::RHIResourceState::DepthRead;
        list->ResourceBarrier(1, &colorBarrier);
        list->ResourceBarrier(1, &depthBarrier);

        list->EndRecording();
        queue->ExecuteCommandLists({ list });
        queue->WaitForGPU();
        queue->EndFrame();

        device->DeleteRenderTargetView(colorRtv);
        device->DeleteDepthStencilView(depthDsv);
        EXPECT_FALSE(colorRtv);
        EXPECT_FALSE(depthDsv);
        device->DeleteTexture(colorTexture);
        device->DeleteTexture(depthTexture);
        EXPECT_FALSE(colorTexture);
        EXPECT_FALSE(depthTexture);
    }

    void TestOffscreenRender()
    {
        Core::SubsystemControl::Init();
        Core::ErrorCapture::RegisterCaptureFunction([](const std::string& message) {
            std::cerr << message << '\n';
            ++GetFailedCount();
        });

        const auto available = RHI::GetBestAvailableRHI();
        bool tested = false;
        for (auto backend : { RHI::RHIType::D3D12, RHI::RHIType::Vulkan })
        {
            if (EnumHasAnyFlags(available, backend))
            {
                std::cout << "Offscreen render: " << RHITypeToString(backend) << '\n';
                RunOffscreenRender(backend);
                if (auto* loader = RHIModule::GetRHILoader())
                    loader->Unload();
                tested = true;
            }
        }
        EXPECT_TRUE(tested, "at least one backend must run the offscreen render test");
        Core::SubsystemControl::Uninstall();
    }
}

TEST_MAIN(TestOffscreenRender)
