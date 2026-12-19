#include <array>
#include <cstdint>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <Subsystem/Subsystem.h>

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
        sourceDesc.InitialData = data.data();
        auto source = device->CreateBuffer(sourceDesc);
        ASSERT_TRUE(source);

        RHI::BufferDesc readbackDesc{};
        readbackDesc.SizeInBytes = destinationOffset + partialSize;
        readbackDesc.MemoryType = RHI::RHIMemoryHeapType::Readback;
        auto readback = device->CreateBuffer(readbackDesc);
        ASSERT_TRUE(readback);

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
        // D3D12 upload returns the buffer to Common. Vulkan leaves it after a transfer write.
        barrier.Transition.StateBefore = backend == RHI::RHIType::D3D12
            ? RHI::RHIResourceState::Common : RHI::RHIResourceState::CopyDest;
        barrier.Transition.StateAfter = RHI::RHIResourceState::CopySource;
        list->ResourceBarrier(1, &barrier);
        list->CopyBufferRegion(readback.get(), 0, source.get(), 0, data.size());
        list->CopyBufferRegion(readback.get(), destinationOffset, source.get(), sourceOffset, partialSize);
        list->EndRecording();
        queue->ExecuteCommandLists({list});
        queue->WaitForGPU();

        const auto* bytes = static_cast<const uint8_t*>(readback->Map());
        ASSERT_TRUE(bytes);
        for (size_t i = 0; i < data.size(); ++i)
            EXPECT_EQ(bytes[i], data[i]);
        for (size_t i = 0; i < partialSize; ++i)
            EXPECT_EQ(bytes[destinationOffset + i], data[sourceOffset + i]);
        readback->Unmap();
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
        for (auto backend : {RHI::RHIType::D3D12, RHI::RHIType::VulKan})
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
