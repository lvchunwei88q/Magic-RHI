#include <cstdint>
#include <vector>

#include <CoreMinimal.h>
#include <RHI.hpp>
#include <Subsystem/Subsystem.h>

#include "../Common/TestFramework.h"

namespace
{
    void CaptureErrorAsFailure(const std::string& message)
    {
        std::cerr << message << '\n';
        ++GetFailedCount();
    }

    int& GetExpectedCaptureCount()
    {
        static int count = 0;
        return count;
    }

    void CaptureExpectedError(const std::string& message)
    {
        (void)message;
        ++GetExpectedCaptureCount();
    }

    // Negative cases should capture exactly one error message and return false.
    template <typename Callable>
    void ExpectRejected(Callable&& callable, std::string_view message)
    {
        const int before = GetExpectedCaptureCount();
        Core::ErrorCapture::RegisterCaptureFunction(CaptureExpectedError);
        const bool bResult = callable();
        Core::ErrorCapture::RegisterCaptureFunction(CaptureErrorAsFailure);
        EXPECT_FALSE(bResult, message);
        EXPECT_EQ(GetExpectedCaptureCount(), before + 1, "rejected descriptor reports one error");
    }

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
        constexpr uint32_t kExpectedTotalDescriptors = 4 + 16 + 16 + 8;

        RHI::DescriptorPoolCreateInfo createInfo{};
        createInfo.PoolSizeCount = static_cast<uint32_t>(sizeof(poolSizes) / sizeof(poolSizes[0]));
        createInfo.PoolSizes = poolSizes;

        auto descriptorPool = device->CreateDescriptorHeap(createInfo);
        ASSERT_TRUE(descriptorPool, "create descriptor pool");
        ASSERT_TRUE(descriptorPool->GetPoolSizeCount() == createInfo.PoolSizeCount,
                    "descriptor pool size entry count matches");
        ASSERT_TRUE(descriptorPool->GetTotalDescriptorCount() == kExpectedTotalDescriptors,
                    "descriptor pool total descriptor count matches the sum of quotas");

        // Slot allocation: indices are handed out within the quota of one type,
        // exhaustion returns an invalid slot, and freed slots can be reused.
        const RHI::RHIDescriptorQuotaType samplerType = RHI::RHIDescriptorQuotaType::Sampler;
        const uint32_t samplerCapacity = descriptorPool->GetRemainingPoolSize(samplerType).DescriptorCount;

        std::vector<RHI::RHIDescriptorSlot> samplerSlots;
        for (uint32_t i = 0; i < samplerCapacity; ++i)
        {
            RHI::RHIDescriptorSlot slot = descriptorPool->AllocateSlot(samplerType);
            ASSERT_TRUE(slot.IsValid(), "allocate sampler slot");
            ASSERT_TRUE(slot.Heap == descriptorPool.get(), "slot belongs to its heap");
            ASSERT_TRUE(slot.Type == samplerType, "slot keeps the requested type");
            ASSERT_TRUE(slot.Index < samplerCapacity, "slot index is within the quota");
            samplerSlots.push_back(slot);
        }

        ASSERT_TRUE(descriptorPool->GetRemainingPoolSize(samplerType).DescriptorCount == 0,
                    "remaining count reaches zero after exhausting the quota");
        ASSERT_TRUE(!descriptorPool->AllocateSlot(samplerType).IsValid(),
                    "allocation fails when the quota is exhausted");

        // Free the last slot: double free must be rejected and reallocation must return the same index.
        const RHI::RHIDescriptorSlot freedSlot = samplerSlots.back();
        ASSERT_TRUE(descriptorPool->FreeSlot(freedSlot), "free an allocated sampler slot");
        ASSERT_TRUE(!descriptorPool->FreeSlot(freedSlot), "double free is rejected");
        ASSERT_TRUE(descriptorPool->GetRemainingPoolSize(samplerType).DescriptorCount == 1,
                    "remaining count is restored after freeing a slot");
        const RHI::RHIDescriptorSlot reusedSlot = descriptorPool->AllocateSlot(samplerType);
        ASSERT_TRUE(reusedSlot.IsValid() && reusedSlot.Index == freedSlot.Index,
                    "freed slot index is reused");
        ASSERT_TRUE(descriptorPool->GetRemainingPoolSize(samplerType).DescriptorCount == 0,
                    "remaining count is consumed again after reuse");

        // A type without a quota in this heap cannot be allocated.
        ASSERT_TRUE(!descriptorPool->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageImage).IsValid(),
                    "allocation fails for a type without quota");

        // A slot that does not belong to this heap cannot be freed.
        RHI::RHIDescriptorSlot foreignSlot = reusedSlot;
        foreignSlot.Heap = nullptr;
        ASSERT_TRUE(!descriptorPool->FreeSlot(foreignSlot), "free rejects a slot without heap");

        // Duplicate descriptor quota types must be rejected.
        const RHI::DescriptorPoolSize duplicatePoolSizes[] = {
            {RHI::RHIDescriptorQuotaType::UniformBuffer, 4},
            {RHI::RHIDescriptorQuotaType::UniformBuffer, 4},
        };
        RHI::DescriptorPoolCreateInfo duplicateInfo{};
        duplicateInfo.PoolSizeCount = static_cast<uint32_t>(sizeof(duplicatePoolSizes) / sizeof(duplicatePoolSizes[0]));
        duplicateInfo.PoolSizes = duplicatePoolSizes;

        bool bDuplicateRejected = false;
        try
        {
            auto invalidPool = device->CreateDescriptorHeap(duplicateInfo);
        }
        catch (const std::exception&)
        {
            bDuplicateRejected = true;
        }
        ASSERT_TRUE(bDuplicateRejected, "duplicate descriptor quota type is rejected");
    }

    // -------------------------------------------------------------------------
    // Descriptor view creation: CBV / SRV / UAV / Sampler factory functions.
    // -------------------------------------------------------------------------
    void TestDescriptorViewCreation(RHI::Device* device, RHI::RHIType backend)
    {
        (void)backend;

        // ---------------------------------------------------------------- Source resources
        RHI::BufferDesc constantDesc{};
        constantDesc.SizeInBytes = 1024;
        constantDesc.BindFlags = RHI::BufferBindFlag::ConstantBuffer;
        auto constantBuffer = device->CreateBuffer(constantDesc);
        ASSERT_TRUE(constantBuffer, "create constant buffer");

        RHI::BufferDesc rawDesc{};
        rawDesc.SizeInBytes = 1024;
        rawDesc.Stride = 0;
        rawDesc.BindFlags = RHI::BufferBindFlag::ShaderResource | RHI::BufferBindFlag::UnorderedAccess;
        auto rawBuffer = device->CreateBuffer(rawDesc);
        ASSERT_TRUE(rawBuffer, "create raw storage buffer");

        RHI::BufferDesc structuredDesc{};
        structuredDesc.SizeInBytes = 1024;
        structuredDesc.Stride = 16;
        structuredDesc.BindFlags = RHI::BufferBindFlag::ShaderResource | RHI::BufferBindFlag::UnorderedAccess;
        auto structuredBuffer = device->CreateBuffer(structuredDesc);
        ASSERT_TRUE(structuredBuffer, "create structured storage buffer");

        RHI::TextureDesc color2DDesc{};
        color2DDesc.Format = RHI::RHITextureFormat::R8G8B8A8_UNORM;
        color2DDesc.Width = 64;
        color2DDesc.Height = 64;
        color2DDesc.Depth = 1;
        color2DDesc.MipLevels = 1;
        color2DDesc.ArrayLayers = 1;
        color2DDesc.SampleCount = 1;
        color2DDesc.Usage = RHI::TextureUsage::ShaderResource | RHI::TextureUsage::UnorderedAccess;
        auto color2D = device->CreateTexture(color2DDesc);
        ASSERT_TRUE(color2D, "create 2D sampled/storage texture");

        RHI::TextureDesc colorArrayDesc = color2DDesc;
        colorArrayDesc.ArrayLayers = 2;
        auto colorArray = device->CreateTexture(colorArrayDesc);
        ASSERT_TRUE(colorArray, "create 2D array sampled/storage texture");

        RHI::TextureDesc color3DDesc = color2DDesc;
        color3DDesc.Width = 16;
        color3DDesc.Height = 16;
        color3DDesc.Depth = 4;
        auto color3D = device->CreateTexture(color3DDesc);
        ASSERT_TRUE(color3D, "create 3D sampled/storage texture");

        // ---------------------------------------------------------------- Descriptor heap
        const RHI::DescriptorPoolSize poolSizes[] = {
            {RHI::RHIDescriptorQuotaType::UniformBuffer,     4},
            {RHI::RHIDescriptorQuotaType::StorageBuffer,     8},
            {RHI::RHIDescriptorQuotaType::SampledImage,      8},
            {RHI::RHIDescriptorQuotaType::StorageImage,      8},
            {RHI::RHIDescriptorQuotaType::UniformTexelBuffer, 1},
            {RHI::RHIDescriptorQuotaType::Sampler,           2},
        };
        RHI::DescriptorPoolCreateInfo createInfo{};
        createInfo.PoolSizeCount = static_cast<uint32_t>(sizeof(poolSizes) / sizeof(poolSizes[0]));
        createInfo.PoolSizes = poolSizes;

        auto descriptorHeap = device->CreateDescriptorHeap(createInfo);
        ASSERT_TRUE(descriptorHeap, "create descriptor heap for views");

        const RHI::RHIDescriptorSlot cbvSlot       = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::UniformBuffer);
        const RHI::RHIDescriptorSlot samplerSlot   = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::Sampler);
        const RHI::RHIDescriptorSlot rawSrvSlot    = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageBuffer);
        const RHI::RHIDescriptorSlot structSrvSlot = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageBuffer);
        const RHI::RHIDescriptorSlot rawUavSlot    = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageBuffer);
        const RHI::RHIDescriptorSlot structUavSlot = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageBuffer);
        const RHI::RHIDescriptorSlot srv2DSlot     = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::SampledImage);
        const RHI::RHIDescriptorSlot srvArraySlot  = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::SampledImage);
        const RHI::RHIDescriptorSlot srv3DSlot     = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::SampledImage);
        const RHI::RHIDescriptorSlot uav2DSlot     = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageImage);
        const RHI::RHIDescriptorSlot uavArraySlot  = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageImage);
        const RHI::RHIDescriptorSlot uav3DSlot     = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::StorageImage);
        const RHI::RHIDescriptorSlot texelSlot     = descriptorHeap->AllocateSlot(RHI::RHIDescriptorQuotaType::UniformTexelBuffer);

        ASSERT_TRUE(cbvSlot.IsValid() && samplerSlot.IsValid(), "allocate CBV and sampler slots");
        ASSERT_TRUE(rawSrvSlot.IsValid() && structSrvSlot.IsValid() && rawUavSlot.IsValid() && structUavSlot.IsValid(),
                    "allocate storage buffer slots");
        ASSERT_TRUE(srv2DSlot.IsValid() && srvArraySlot.IsValid() && srv3DSlot.IsValid(),
                    "allocate sampled image slots");
        ASSERT_TRUE(uav2DSlot.IsValid() && uavArraySlot.IsValid() && uav3DSlot.IsValid(),
                    "allocate storage image slots");
        ASSERT_TRUE(texelSlot.IsValid(), "allocate texel buffer slot");

        // ---------------------------------------------------------------- Constant buffer view
        RHI::ConstantBufferViewDesc cbvDesc{};
        cbvDesc.Buffer = constantBuffer.get();
        cbvDesc.Offset = 0;
        cbvDesc.SizeInBytes = 0; // Use the remaining buffer size.
        EXPECT_TRUE(descriptorHeap->CreateConstantBufferView(cbvSlot, cbvDesc),
                    "create CBV covering the remaining buffer size");

        cbvDesc.Offset = 256;
        cbvDesc.SizeInBytes = 256;
        EXPECT_TRUE(descriptorHeap->CreateConstantBufferView(cbvSlot, cbvDesc),
                    "create CBV with an explicit subrange");

        // ---------------------------------------------------------------- Shader resource view
        RHI::ShaderResourceViewDesc srvDesc{};
        srvDesc.Buffer = rawBuffer.get();
        srvDesc.Offset = 256;
        srvDesc.SizeInBytes = 256;
        EXPECT_TRUE(descriptorHeap->CreateShaderResourceView(rawSrvSlot, srvDesc),
                    "create raw buffer SRV");

        srvDesc.Buffer = structuredBuffer.get();
        EXPECT_TRUE(descriptorHeap->CreateShaderResourceView(structSrvSlot, srvDesc),
                    "create structured buffer SRV");

        RHI::ShaderResourceViewDesc textureSrvDesc{};
        textureSrvDesc.Texture = color2D.get();
        textureSrvDesc.TextureView.ViewType = RHI::TextureViewType::Texture2D;
        EXPECT_TRUE(descriptorHeap->CreateShaderResourceView(srv2DSlot, textureSrvDesc),
                    "create 2D texture SRV");
        textureSrvDesc.Texture = colorArray.get();
        textureSrvDesc.TextureView.ViewType = RHI::TextureViewType::Texture2DArray;
        EXPECT_TRUE(descriptorHeap->CreateShaderResourceView(srvArraySlot, textureSrvDesc),
                    "create 2D array texture SRV");
        textureSrvDesc.TextureView.BaseArrayLayer = 1;
        textureSrvDesc.TextureView.ArrayLayerCount = 1;
        EXPECT_TRUE(descriptorHeap->CreateShaderResourceView(srvArraySlot, textureSrvDesc),
                    "create 2D array texture SRV covering one explicit layer");
        textureSrvDesc.TextureView.BaseArrayLayer = 0;
        textureSrvDesc.TextureView.ArrayLayerCount = 0;
        textureSrvDesc.Texture = color3D.get();
        textureSrvDesc.TextureView.ViewType = RHI::TextureViewType::Texture3D;
        EXPECT_TRUE(descriptorHeap->CreateShaderResourceView(srv3DSlot, textureSrvDesc),
                    "create 3D texture SRV");

        // Overwriting the same slot requires Vulkan to destroy the old image view.
        textureSrvDesc.Texture = color2D.get();
        textureSrvDesc.TextureView.ViewType = RHI::TextureViewType::Texture2D;
        EXPECT_TRUE(descriptorHeap->CreateShaderResourceView(srv2DSlot, textureSrvDesc),
                    "overwrite an existing texture SRV slot");

        // ---------------------------------------------------------------- Unordered access view
        RHI::UnorderedAccessViewDesc uavDesc{};
        uavDesc.Buffer = rawBuffer.get();
        uavDesc.Offset = 256;
        uavDesc.SizeInBytes = 256;
        EXPECT_TRUE(descriptorHeap->CreateUnorderedAccessView(rawUavSlot, uavDesc),
                    "create raw buffer UAV");

        uavDesc.Buffer = structuredBuffer.get();
        EXPECT_TRUE(descriptorHeap->CreateUnorderedAccessView(structUavSlot, uavDesc),
                    "create structured buffer UAV");

        RHI::UnorderedAccessViewDesc textureUavDesc{};
        textureUavDesc.Texture = color2D.get();
        textureUavDesc.TextureView.ViewType = RHI::TextureViewType::Texture2D;
        EXPECT_TRUE(descriptorHeap->CreateUnorderedAccessView(uav2DSlot, textureUavDesc),
                    "create 2D texture UAV");
        textureUavDesc.Texture = colorArray.get();
        textureUavDesc.TextureView.ViewType = RHI::TextureViewType::Texture2DArray;
        EXPECT_TRUE(descriptorHeap->CreateUnorderedAccessView(uavArraySlot, textureUavDesc),
                    "create 2D array texture UAV");
        textureUavDesc.TextureView.BaseArrayLayer = 1;
        textureUavDesc.TextureView.ArrayLayerCount = 1;
        EXPECT_TRUE(descriptorHeap->CreateUnorderedAccessView(uavArraySlot, textureUavDesc),
                    "create 2D array texture UAV covering one explicit layer");
        textureUavDesc.TextureView.BaseArrayLayer = 0;
        textureUavDesc.TextureView.ArrayLayerCount = 0;
        textureUavDesc.Texture = color3D.get();
        textureUavDesc.TextureView.ViewType = RHI::TextureViewType::Texture3D;
        EXPECT_TRUE(descriptorHeap->CreateUnorderedAccessView(uav3DSlot, textureUavDesc),
                    "create 3D texture UAV");

        // ---------------------------------------------------------------- Sampler descriptor
        RHI::SamplerStateDesc samplerDesc{};
        EXPECT_TRUE(descriptorHeap->CreateSampler(samplerSlot, samplerDesc),
                    "create sampler descriptor");

        // ---------------------------------------------------------------- Descriptions that should be rejected
        ExpectRejected([&] {
            RHI::ConstantBufferViewDesc emptyDesc{};
            return descriptorHeap->CreateConstantBufferView(cbvSlot, emptyDesc);
        }, "CBV rejects a null buffer");

        ExpectRejected([&] {
            return descriptorHeap->CreateConstantBufferView(rawSrvSlot, cbvDesc);
        }, "CBV rejects a slot of the wrong descriptor type");

        ExpectRejected([&] {
            RHI::ConstantBufferViewDesc badDesc = cbvDesc;
            badDesc.Buffer = constantBuffer.get();
            badDesc.Offset = 128; // Not 256-byte aligned.
            badDesc.SizeInBytes = 256;
            return descriptorHeap->CreateConstantBufferView(cbvSlot, badDesc);
        }, "CBV rejects a misaligned offset");

        ExpectRejected([&] {
            RHI::ConstantBufferViewDesc badDesc = cbvDesc;
            badDesc.Buffer = constantBuffer.get();
            badDesc.Offset = 0;
            badDesc.SizeInBytes = 128; // Not a multiple of 256.
            return descriptorHeap->CreateConstantBufferView(cbvSlot, badDesc);
        }, "CBV rejects a non-256-byte size");

        ExpectRejected([&] {
            RHI::ConstantBufferViewDesc badDesc = cbvDesc;
            badDesc.Buffer = constantBuffer.get();
            badDesc.Offset = constantBuffer->GetSize();
            badDesc.SizeInBytes = 0;
            return descriptorHeap->CreateConstantBufferView(cbvSlot, badDesc);
        }, "CBV rejects a range outside the buffer");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Buffer = rawBuffer.get();
            badDesc.Texture = color2D.get();
            return descriptorHeap->CreateShaderResourceView(rawSrvSlot, badDesc);
        }, "SRV rejects a description setting both Buffer and Texture");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            return descriptorHeap->CreateShaderResourceView(rawSrvSlot, badDesc);
        }, "SRV rejects a description setting neither Buffer nor Texture");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Buffer = rawBuffer.get();
            badDesc.Offset = 258; // Not 4-byte aligned.
            badDesc.SizeInBytes = 4;
            return descriptorHeap->CreateShaderResourceView(rawSrvSlot, badDesc);
        }, "raw buffer SRV rejects a misaligned offset");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Buffer = structuredBuffer.get();
            badDesc.Offset = 256;
            badDesc.SizeInBytes = 24; // Not a multiple of the 16-byte stride.
            return descriptorHeap->CreateShaderResourceView(structSrvSlot, badDesc);
        }, "structured buffer SRV rejects a size not aligned to stride");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Buffer = rawBuffer.get();
            badDesc.Offset = 256;
            badDesc.SizeInBytes = 256;
            return descriptorHeap->CreateShaderResourceView(texelSlot, badDesc);
        }, "SRV rejects a texel buffer slot (texel buffers are not supported yet)");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Texture = color2D.get();
            badDesc.TextureView.ViewType = RHI::TextureViewType::Texture3D;
            return descriptorHeap->CreateShaderResourceView(srv2DSlot, badDesc);
        }, "texture SRV rejects a view type that does not match the texture shape");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Texture = color2D.get();
            badDesc.TextureView.BaseMipLevel = 1;
            return descriptorHeap->CreateShaderResourceView(srv2DSlot, badDesc);
        }, "texture SRV rejects a mip level outside the texture");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Texture = colorArray.get();
            badDesc.TextureView.ViewType = RHI::TextureViewType::Texture2DArray;
            badDesc.TextureView.BaseArrayLayer = 1;
            badDesc.TextureView.ArrayLayerCount = 2;
            return descriptorHeap->CreateShaderResourceView(srvArraySlot, badDesc);
        }, "texture SRV rejects an array layer range outside the texture");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Texture = color2D.get();
            badDesc.TextureView.Aspect = RHI::RHIImageAspect::Depth;
            return descriptorHeap->CreateShaderResourceView(srv2DSlot, badDesc);
        }, "texture SRV rejects a depth aspect on a color format");

        ExpectRejected([&] {
            RHI::ShaderResourceViewDesc badDesc{};
            badDesc.Texture = color2D.get();
            badDesc.TextureView.Format = RHI::RHITextureFormat::R8G8B8A8_UINT;
            return descriptorHeap->CreateShaderResourceView(srv2DSlot, badDesc);
        }, "texture SRV rejects a view format that differs from the texture format");

        device->DeleteBuffer(constantBuffer);
        device->DeleteBuffer(rawBuffer);
        device->DeleteBuffer(structuredBuffer);
        device->DeleteTexture(color2D);
        device->DeleteTexture(colorArray);
        device->DeleteTexture(color3D);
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
        TestDescriptorViewCreation(device.get(), backend);
        TestRootSignatureCreation(device.get(), backend);
    }

    void TestResourceDescriptorRootSig()
    {
        Core::SubsystemControl::Init();
        Core::ErrorCapture::RegisterCaptureFunction(CaptureErrorAsFailure);

        const auto available = RHI::GetBestAvailableRHI();
        bool tested = false;

        for (auto backend : {RHI::RHIType::D3D12, RHI::RHIType::Vulkan})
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
