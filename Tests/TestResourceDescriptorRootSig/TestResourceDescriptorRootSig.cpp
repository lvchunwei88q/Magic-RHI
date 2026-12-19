#include <cstdint>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <Subsystem/Subsystem.h>

#include "../Common/TestFramework.h"

namespace
{
    // -------------------------------------------------------------------------
    // Resource creation: buffers / textures, optionally placed in a memory pool.
    // -------------------------------------------------------------------------
    void TestResourceCreation(RHI::Device* device, RHI::RHIType backend)
    {
        (void)backend;

        RHI::BufferDesc bufferDesc{};
        bufferDesc.SizeInBytes = 64;
        bufferDesc.MemoryType = RHI::RHIMemoryHeapType::Readback;

        auto buffer = device->CreateBuffer(bufferDesc);
        ASSERT_TRUE(buffer, "create readback buffer");

        // Explicit resource memory pools. Only creation/destruction is covered for
        // now; resources are not allocated from these pools yet.
        const RHI::RHIMemoryHeapType heapTypes[] = {
            RHI::RHIMemoryHeapType::Default,
            RHI::RHIMemoryHeapType::Upload,
            RHI::RHIMemoryHeapType::Readback,
        };

        for (RHI::RHIMemoryHeapType heapType : heapTypes)
        {
            RHI::RHIPoolDesc poolDesc{};
            poolDesc.MemoryType = heapType;

            auto memoryPool = device->CreateMemoryPool(poolDesc);
            ASSERT_TRUE(memoryPool, "create memory pool");
            ASSERT_TRUE(memoryPool->GetMemoryHeapType() == heapType,
                        "memory pool heap type matches the requested type");
        }

        // TODO: texture creation.
        // TODO: allocate a buffer/texture from an explicit RHIMemoryPool.
    }

    // -------------------------------------------------------------------------
    // Descriptor pool creation: quota-based RHIDescriptorHeap
    // (D3D12 descriptor heaps / a Vulkan VkDescriptorPool).
    // -------------------------------------------------------------------------
    void TestDescriptorPoolCreation(RHI::Device* device, RHI::RHIType backend)
    {
        (void)backend;

        // Include both a sampler quota and resource quotas so the D3D12 backend
        // creates its sampler heap and its CBV/SRV/UAV heap.
        const RHI::DescriptorPoolSize poolSizes[] = {
            {RHI::RHIDescriptorQuotaType::Sampler,       4},
            {RHI::RHIDescriptorQuotaType::SampledImage,  16},
            {RHI::RHIDescriptorQuotaType::UniformBuffer, 16},
            {RHI::RHIDescriptorQuotaType::StorageBuffer,  8},
        };
        constexpr uint32_t kMaxSets = 32;
        constexpr uint32_t kExpectedTotalDescriptors = 4 + 16 + 16 + 8;

        RHI::DescriptorPoolCreateInfo createInfo{};
        createInfo.MaxSets = kMaxSets;
        createInfo.PoolSizeCount = static_cast<uint32_t>(sizeof(poolSizes) / sizeof(poolSizes[0]));
        createInfo.PoolSizes = poolSizes;

        auto descriptorPool = device->CreateDescriptorHeap(createInfo);
        ASSERT_TRUE(descriptorPool, "create descriptor pool");
        ASSERT_TRUE(descriptorPool->GetMaxSets() == kMaxSets,
                    "descriptor pool max sets matches the requested value");
        ASSERT_TRUE(descriptorPool->GetPoolSizeCount() == createInfo.PoolSizeCount,
                    "descriptor pool size entry count matches");
        ASSERT_TRUE(descriptorPool->GetTotalDescriptorCount() == kExpectedTotalDescriptors,
                    "descriptor pool total descriptor count matches the sum of quotas");
    }

    // -------------------------------------------------------------------------
    // Root signature / pipeline layout creation.
    // -------------------------------------------------------------------------
    void TestRootSignatureCreation(RHI::Device* device, RHI::RHIType backend)
    {
        (void)device;
        (void)backend;

        // TODO: fill a RootSignatureDesc and call device->CreateRootSignature(...),
        //       then verify the returned RHIRootSignature for each backend.
    }

    void RunResourceDescriptorRootSig(RHI::RHIType backend)
    {
        auto* loader = RHIModule::GetRHILoader();
        ASSERT_TRUE(loader && loader->Load(backend));

        auto device = loader->CreateDevice();
        ASSERT_TRUE(device && device->Initialize() && device->IsValid());

        TestResourceCreation(device.get(), backend);
        TestDescriptorPoolCreation(device.get(), backend);
        TestRootSignatureCreation(device.get(), backend);
    }

    void TestResourceDescriptorRootSig()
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
                std::cout << "Resource/Descriptor/RootSignature: "
                          << RHITypeToString(backend) << '\n';
                RunResourceDescriptorRootSig(backend);

                if (auto* loader = RHIModule::GetRHILoader())
                    loader->Unload();

                tested = true;
            }
        }

        EXPECT_TRUE(tested, "at least one RHI backend is available");
        Core::SubsystemControl::Uninstall();
    }
}

TEST_MAIN(TestResourceDescriptorRootSig)
