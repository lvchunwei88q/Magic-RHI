#pragma once

#include <cstdint>
#include <cstring>
#include <memory>

#include <RHI.h>

// Creates a Default-heap buffer and uploads its initial content through an explicit
// Upload-heap staging buffer + copy queue submission. This replaces the removed implicit
// initial-data upload path that buffer creation used to perform.
inline std::shared_ptr<RHI::RHIDefaultBuffer> CreateDefaultBufferWithData(
    RHI::Device* device,
    const RHI::BufferDesc& desc,
    const void* data,
    uint64_t sizeInBytes)
{
    if (device == nullptr || data == nullptr || sizeInBytes != desc.SizeInBytes)
        return nullptr;

    RHI::BufferDesc stagingDesc{};
    stagingDesc.SizeInBytes = sizeInBytes;
    auto staging = device->CreateUploadBuffer(stagingDesc);
    if (!staging)
        return nullptr;

    void* mapped = staging->MapWrite();
    if (mapped == nullptr)
        return nullptr;
    std::memcpy(mapped, data, static_cast<size_t>(sizeInBytes));
    staging->UnmapWrite();

    auto buffer = device->CreateDefaultBuffer(desc);
    if (!buffer)
        return nullptr;

    auto* queue = device->GetBasicCommandQueue(RHI::RHICmdType::Copy);
    auto pool = device->CreateCommandPool(RHI::RHICmdType::Copy);
    if (!queue || !pool)
        return nullptr;
    auto list = device->CreateCommandList(pool);
    if (!list)
        return nullptr;

    list->BeginRecording();
    RHI::BarrierDesc barrier{};
    barrier.Type = RHI::ResourceBarrierType::Transition;
    barrier.ResourceType = RHI::BarrierResourceType::Buffer;
    barrier.Transition.pResource = buffer.get();
    barrier.Transition.Subresource = UINT32_MAX;
    barrier.Transition.StateBefore = RHI::RHIResourceState::Common;
    barrier.Transition.StateAfter = RHI::RHIResourceState::CopyDest;
    list->ResourceBarrier(1, &barrier);

    list->CopyBufferRegion(buffer.get(), 0, staging.get(), 0, sizeInBytes);

    barrier.Transition.StateBefore = RHI::RHIResourceState::CopyDest;
    barrier.Transition.StateAfter = RHI::RHIResourceState::Common;
    list->ResourceBarrier(1, &barrier);
    list->EndRecording();

    queue->ExecuteCommandLists({list});
    queue->WaitForGPU();

    return buffer;
}