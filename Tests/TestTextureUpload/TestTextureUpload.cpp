#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>

#include <CoreMinimal.h>
#include <RHI.h>
#include <Subsystem/Subsystem.h>

#include "../Common/TestFramework.h"

namespace
{
    void RunTextureUpload(RHI::RHIType backend)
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

        constexpr uint32_t Width = 5;
        constexpr uint32_t Height = 3;
        constexpr uint32_t BytesPerPixel = 4;
        constexpr uint32_t RowPitch = 256;
        constexpr uint32_t BufferSize = RowPitch * Height;

        std::array<uint8_t, Width * Height * BytesPerPixel> pixels{};
        for (uint32_t y = 0; y < Height; ++y)
        {
            for (uint32_t x = 0; x < Width; ++x)
            {
                const uint32_t index = (y * Width + x) * BytesPerPixel;
                pixels[index + 0] = static_cast<uint8_t>(x * 31 + y * 7 + 1);
                pixels[index + 1] = static_cast<uint8_t>(x * 13 + y * 29 + 63);
                pixels[index + 2] = static_cast<uint8_t>(x * 47 + y * 5 + 127);
                pixels[index + 3] = static_cast<uint8_t>(x * 3 + y * 17 + 200);
            }
        }

        RHI::BufferDesc uploadDesc{};
        uploadDesc.SizeInBytes = BufferSize;
        auto uploadBuffer = device->CreateUploadBuffer(uploadDesc);
        ASSERT_TRUE(uploadBuffer, "upload buffer creation");

        void* mappedUpload = uploadBuffer->MapWrite();
        ASSERT_TRUE(mappedUpload, "upload buffer mapping");
        auto* uploadBytes = static_cast<uint8_t*>(mappedUpload);
        std::memset(uploadBytes, 0, BufferSize);
        for (uint32_t y = 0; y < Height; ++y)
        {
            std::memcpy(
                uploadBytes + y * RowPitch,
                pixels.data() + y * Width * BytesPerPixel,
                Width * BytesPerPixel);
        }
        uploadBuffer->UnmapWrite();

        RHI::BufferDesc readbackDesc{};
        readbackDesc.SizeInBytes = BufferSize;
        auto readbackBuffer = device->CreateReadbackBuffer(readbackDesc);
        ASSERT_TRUE(readbackBuffer, "readback buffer creation");

        RHI::TextureDesc textureDesc{};
        textureDesc.Format = RHI::RHITextureFormat::R8G8B8A8_UNORM;
        textureDesc.Width = Width;
        textureDesc.Height = Height;
        textureDesc.Depth = 1;
        textureDesc.MipLevels = 1;
        textureDesc.ArrayLayers = 1;
        textureDesc.SampleCount = 1;
        textureDesc.Usage = RHI::TextureUsage::ShaderResource
                          | RHI::TextureUsage::CopyDest
                          | RHI::TextureUsage::CopySource;
        textureDesc.InitialState = RHI::RHIResourceState::Common;
        auto texture = device->CreateTexture(textureDesc);
        ASSERT_TRUE(texture, "upload texture creation");

        RHI::RHITextureCopyDesc copyDesc{};
        copyDesc.RowPitch = RowPitch;

        // Transition to CopyDest for the upload, to the shader-resource state as if upload had
        // finished, and finally to CopySource for the readback.
        RHI::BarrierDesc textureBarrier{};
        textureBarrier.Type = RHI::ResourceBarrierType::Transition;
        textureBarrier.ResourceType = RHI::BarrierResourceType::Texture;
        textureBarrier.Transition.pResource = texture.get();
        textureBarrier.Transition.Subresource = UINT32_MAX;
        textureBarrier.Transition.StateBefore = RHI::RHIResourceState::Common;
        textureBarrier.Transition.StateAfter = RHI::RHIResourceState::CopyDest;

        queue->BeginFrame();
        list->BeginRecording();

        list->ResourceBarrier(1, &textureBarrier);
        list->CopyBufferToTexture(texture.get(), uploadBuffer.get(), copyDesc);

        textureBarrier.Transition.StateBefore = RHI::RHIResourceState::CopyDest;
        textureBarrier.Transition.StateAfter = RHI::RHIResourceState::AllShaderResource;
        list->ResourceBarrier(1, &textureBarrier);

        textureBarrier.Transition.StateBefore = RHI::RHIResourceState::AllShaderResource;
        textureBarrier.Transition.StateAfter = RHI::RHIResourceState::CopySource;
        list->ResourceBarrier(1, &textureBarrier);

        list->CopyTextureToBuffer(readbackBuffer.get(), texture.get(), copyDesc);

        list->EndRecording();
        queue->ExecuteCommandLists({list});
        queue->WaitForGPU();
        queue->EndFrame();

        const auto* readbackBytes = static_cast<const uint8_t*>(readbackBuffer->MapRead());
        ASSERT_TRUE(readbackBytes, "readback buffer mapping");
        for (uint32_t y = 0; y < Height; ++y)
        {
            for (uint32_t x = 0; x < Width; ++x)
            {
                for (uint32_t channel = 0; channel < BytesPerPixel; ++channel)
                {
                    const uint32_t sourceIndex = (y * Width + x) * BytesPerPixel + channel;
                    const uint32_t readbackIndex = y * RowPitch + x * BytesPerPixel + channel;
                    EXPECT_EQ(readbackBytes[readbackIndex], pixels[sourceIndex],
                        "uploaded pixel must match the source data");
                }
            }
        }
        readbackBuffer->UnmapRead();
    }

    void TestTextureUpload()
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
                std::cout << "Texture upload: " << RHITypeToString(backend) << '\n';
                RunTextureUpload(backend);
                if (auto* loader = RHIModule::GetRHILoader())
                    loader->Unload();
                tested = true;
            }
        }
        EXPECT_TRUE(tested);
        Core::SubsystemControl::Uninstall();
    }
}

TEST_MAIN(TestTextureUpload)