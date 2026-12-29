#include <array>
#include <cstdint>

#include <CoreMinimal.h>
#include <RHI.h>
#include <Subsystem/Subsystem.h>

#include "../Common/TestBufferUtils.h"
#include "../Common/TestFramework.h"

namespace
{
    void RunBufferCopy(RHI::RHIType backend)
    {
        auto* loader = RHIModule::GetRHILoader();
        ASSERT_TRUE(loader && loader->Load(backend));
        auto device = loader->CreateDevice();
        ASSERT_TRUE(device && device->Initialize() && device->IsValid());

        std::array<uint8_t, 64> data{};
        for (size_t i = 0; i < data.size(); ++i)
            data[i] = static_cast<uint8_t>(i * 37 + 11);

        constexpr uint64_t sourceOffset = 12;
        constexpr uint64_t destinationOffset = 72;
        constexpr uint64_t partialSize = 20;

        RHI::BufferDesc sourceDesc{};
        sourceDesc.SizeInBytes = data.size();
        auto source = CreateDefaultBufferWithData(device.get(), sourceDesc, data.data(), data.size());
        ASSERT_TRUE(source);

        RHI::BufferDesc wholeReadbackDesc{};
        wholeReadbackDesc.SizeInBytes = data.size();
        auto wholeReadback = device->CreateReadbackBuffer(wholeReadbackDesc);
        ASSERT_TRUE(wholeReadback);

        RHI::BufferDesc partialReadbackDesc{};
        partialReadbackDesc.SizeInBytes = destinationOffset + partialSize;
        auto partialReadback = device->CreateReadbackBuffer(partialReadbackDesc);
        ASSERT_TRUE(partialReadback);

        auto* queue = device->GetBasicCommandQueue(RHI::RHICmdType::Copy);
        auto pool = device->CreateCommandPool(RHI::RHICmdType::Copy);
        ASSERT_TRUE(queue && pool);
        auto list = device->CreateCommandList(pool);
        ASSERT_TRUE(list);

        list->BeginRecording();
        RHI::BarrierDesc barrier{};
        barrier.Type = RHI::ResourceBarrierType::Transition;
        barrier.ResourceType = RHI::BarrierResourceType::Buffer;
        barrier.Transition.pResource = source.get();
        barrier.Transition.Subresource = UINT32_MAX;
        // The staging upload helper leaves the source buffer in Common on both backends.
        barrier.Transition.StateBefore = RHI::RHIResourceState::Common;
        barrier.Transition.StateAfter = RHI::RHIResourceState::CopySource;
        list->ResourceBarrier(1, &barrier);
        list->CopyBufferToBuffer(wholeReadback.get(), source.get());
        list->CopyBufferRegion(partialReadback.get(), destinationOffset, source.get(), sourceOffset, partialSize);
        list->EndRecording();
        queue->ExecuteCommandLists({list});
        queue->WaitForGPU();

        const auto* wholeBytes = static_cast<const uint8_t*>(wholeReadback->MapRead());
        ASSERT_TRUE(wholeBytes);
        for (size_t i = 0; i < data.size(); ++i)
            EXPECT_EQ(wholeBytes[i], data[i]);
        wholeReadback->UnmapRead();

        const auto* partialBytes = static_cast<const uint8_t*>(partialReadback->MapRead());
        ASSERT_TRUE(partialBytes);
        for (size_t i = 0; i < partialSize; ++i)
            EXPECT_EQ(partialBytes[destinationOffset + i], data[sourceOffset + i]);
        partialReadback->UnmapRead();
    }

    void TestBufferCopy()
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
                std::cout << "Buffer copy: " << RHITypeToString(backend) << '\n';
                RunBufferCopy(backend);
                if (auto* loader = RHIModule::GetRHILoader())
                    loader->Unload();
                tested = true;
            }
        }
        EXPECT_TRUE(tested);
        Core::SubsystemControl::Uninstall();
    }
}

TEST_MAIN(TestBufferCopy)
