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
        bufferDesc.HeapType = RHI::BufferHeapType::Readback;

        auto buffer = device->CreateBuffer(bufferDesc);
        ASSERT_TRUE(buffer, "create readback buffer");

        // TODO: texture creation.
        // TODO: create an explicit RHIMemoryPool via the device factory and allocate from it.
    }

    // -------------------------------------------------------------------------
    // Descriptor pool creation: quota-based RHIDescriptorHeap (VmaPool/VkDescriptorPool
    // style model). Blocked on a Device::CreateDescriptorPool factory.
    // -------------------------------------------------------------------------
    void TestDescriptorPoolCreation(RHI::Device* device, RHI::RHIType backend)
    {
        (void)device;
        (void)backend;

        // TODO: build a DescriptorPoolCreateInfo with RHIDescriptorQuotaType quotas,
        //       call the future device factory, and verify the native pool/heap.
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
