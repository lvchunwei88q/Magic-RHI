/*
 * Because we used a forward declaration with smart pointers,
 * we need to include the header file with the implementation first.
 */
 #include <Common/Checker.h>
#include "RHICommandListD3D12.h"
#include "RHIResourceD3D12.h"
#include "RHID3D12.h"
#include "RHIFormatD3D12.h"
#include "D3D12StateConversion.h"

namespace RHI
{
    namespace
    {
        // D3D12 Conversion
        D3D12_HEAP_TYPE ToD3D12HeapType(RHIMemoryHeapType type)
        {
            switch (type)
            {
            case RHIMemoryHeapType::Default:  return D3D12_HEAP_TYPE_DEFAULT;
            case RHIMemoryHeapType::Upload:   return D3D12_HEAP_TYPE_UPLOAD;
            case RHIMemoryHeapType::Readback: return D3D12_HEAP_TYPE_READBACK;
            default:                       return D3D12_HEAP_TYPE_DEFAULT;
            }
        }

        D3D12_RESOURCE_STATES ToD3D12InitialState(RHIMemoryHeapType type)
        {
            switch (type)
            {
            case RHIMemoryHeapType::Default:  return D3D12_RESOURCE_STATE_COMMON;
            case RHIMemoryHeapType::Upload:   return D3D12_RESOURCE_STATE_GENERIC_READ;
            case RHIMemoryHeapType::Readback: return D3D12_RESOURCE_STATE_COPY_DEST;
            default:                       return D3D12_RESOURCE_STATE_COMMON;
            }
        }

        D3D12_FILTER ConvertFilter(SamplerFilter filter)
        {
            switch (filter)
            {
            case SamplerFilter::Point:
                return D3D12_FILTER_MIN_MAG_MIP_POINT;
            case SamplerFilter::Bilinear:
                return D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            case SamplerFilter::Trilinear:
                return D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            case SamplerFilter::Anisotropic:
                return D3D12_FILTER_ANISOTROPIC;
            default:
                return D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            }
        }

        D3D12_TEXTURE_ADDRESS_MODE ConvertAddressMode(SamplerAddressMode mode)
        {
            switch (mode)
            {
            case SamplerAddressMode::Wrap:
                return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            case SamplerAddressMode::Mirror:
                return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
            case SamplerAddressMode::Clamp:
                return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            case SamplerAddressMode::Border:
                return D3D12_TEXTURE_ADDRESS_MODE_BORDER;
            case SamplerAddressMode::MirrorOnce:
                return D3D12_TEXTURE_ADDRESS_MODE_MIRROR_ONCE;
            default:
                return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            }
        }

        D3D12_COMPARISON_FUNC ConvertComparisonFunc(RHICompareFunc func)
        {
            switch (func)
            {
            case RHICompareFunc::Never:
                return D3D12_COMPARISON_FUNC_NEVER;
            case RHICompareFunc::Less:
                return D3D12_COMPARISON_FUNC_LESS;
            case RHICompareFunc::Equal:
                return D3D12_COMPARISON_FUNC_EQUAL;
            case RHICompareFunc::LessEqual:
                return D3D12_COMPARISON_FUNC_LESS_EQUAL;
            case RHICompareFunc::Greater:
                return D3D12_COMPARISON_FUNC_GREATER;
            case RHICompareFunc::NotEqual:
                return D3D12_COMPARISON_FUNC_NOT_EQUAL;
            case RHICompareFunc::GreaterEqual:
                return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
            case RHICompareFunc::Always:
                return D3D12_COMPARISON_FUNC_ALWAYS;
            default:
                return D3D12_COMPARISON_FUNC_NEVER;
            }
        }

        D3D12_RESOURCE_FLAGS ConvertBindFlagsToResourceFlags(BufferBindFlag BindFlags)
        {
            D3D12_RESOURCE_FLAGS Flags = D3D12_RESOURCE_FLAG_NONE;
            
            // UAV
            if (EnumHasAnyFlags(BindFlags, BufferBindFlag::UnorderedAccess))
            {
                Flags = static_cast<D3D12_RESOURCE_FLAGS>(
                    static_cast<uint32_t>(Flags) | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS
                );
            }
            
            // RenderTarget
            if (EnumHasAnyFlags(BindFlags, BufferBindFlag::RenderTarget))
            {
                Flags = static_cast<D3D12_RESOURCE_FLAGS>(
                    static_cast<uint32_t>(Flags) | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET
                );
            }
            
            // DepthStencilTarget
            if (EnumHasAnyFlags(BindFlags, BufferBindFlag::DepthStencil))
            {
                Flags = static_cast<D3D12_RESOURCE_FLAGS>(
                    static_cast<uint32_t>(Flags) | D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL
                );
            }
            
            if (!EnumHasAnyFlags(BindFlags, BufferBindFlag::ShaderResource) &&
                !EnumHasAnyFlags(BindFlags, BufferBindFlag::ConstantBuffer))
            {
                // 如果不是作为 SRV 使用，可以禁止着色器资源访问
                Flags = static_cast<D3D12_RESOURCE_FLAGS>(
                    static_cast<uint32_t>(Flags) | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE
                );
            }
            
            return Flags;
        }

        bool IsPowerOfTwo(uint32_t value)
        {
            return value != 0 && (value & (value - 1)) == 0;
        }
    }

    std::shared_ptr<RHISamplerState> DeviceD3D12::CreateSamplerState(const SamplerStateDesc& desc)
    {
        D3D12_SAMPLER_DESC samplerDesc = {};
        samplerDesc.Filter = ConvertFilter(desc.Filter);
        samplerDesc.AddressU = ConvertAddressMode(desc.AddressU);
        samplerDesc.AddressV = ConvertAddressMode(desc.AddressV);
        samplerDesc.AddressW = ConvertAddressMode(desc.AddressW);
        samplerDesc.MipLODBias = desc.MipLODBias;
        samplerDesc.MaxAnisotropy = desc.MaxAnisotropy;
        samplerDesc.ComparisonFunc = ConvertComparisonFunc(desc.ComparisonFunc);
        samplerDesc.BorderColor[0] = desc.BorderColor[0];
        samplerDesc.BorderColor[1] = desc.BorderColor[1];
        samplerDesc.BorderColor[2] = desc.BorderColor[2];
        samplerDesc.BorderColor[3] = desc.BorderColor[3];
        samplerDesc.MinLOD = desc.MinLOD;
        samplerDesc.MaxLOD = desc.MaxLOD;

        // Descriptor heap allocation is removed from the device; sampler descriptors will be
        // created through the new explicit path. Keep the state object with an invalid handle.
        return std::make_shared<SamplerStateD3D12>(samplerDesc);
    }

    void DeviceD3D12::DeleteSamplerState(std::shared_ptr<RHISamplerState>& samplerState) 
    {
        // Descriptor slot recycling moves to the new allocator.
        samplerState.reset();
    }

    std::shared_ptr<RHIBuffer> DeviceD3D12::CreateBuffer(BufferDesc& desc, RHIMemoryPool* pool)
    {
        D3D12MA::Allocator* allocator = SharedD3D12ContextLoacl.Allocator;
        ThrowIf(allocator == nullptr, "D3D12MA allocator is not initialized");

        auto isConstantBuffer = [](BufferBindFlag flag) -> bool {
            return flag == BufferBindFlag::ConstantBuffer;
        };
        
        desc.SizeInBytes = isConstantBuffer(desc.BindFlags) ? AlignUp(desc.SizeInBytes, 256) : desc.SizeInBytes;

        D3D12_RESOURCE_DESC resourceDesc = CD3DX12_RESOURCE_DESC::Buffer(
            desc.SizeInBytes, ConvertBindFlagsToResourceFlags(desc.BindFlags));

        D3D12MA::ALLOCATION_DESC allocationDesc{};
        allocationDesc.ExtraHeapFlags = D3D12_HEAP_FLAG_NONE;
        if (pool != nullptr)
        {
            ThrowIf(pool->GetMemoryHeapType() != desc.MemoryType,
                "CreateBuffer: pool memory type does not match BufferDesc.MemoryType");
            allocationDesc.CustomPool = static_cast<MemoryPoolD3D12*>(pool)->GetPool();

            // Reject a buffer larger than the pool block size up front instead of waiting for backend allocation to fail.
            if (pool->GetBlockSize() > 0 && desc.SizeInBytes > pool->GetBlockSize())
            {
                Core::ErrorCapture::Capture("CreateBuffer: requested size " + std::to_string(desc.SizeInBytes) +
                    " bytes exceeds pool block size " + std::to_string(pool->GetBlockSize()) + " bytes");
                return nullptr;
            }
        }
        else
        {
            allocationDesc.HeapType = ToD3D12HeapType(desc.MemoryType);
        }

        auto InitBufferData = [&](ComPtr<ID3D12Resource>& pResource){
            void* pData;
            ThrowIfFailed(pResource->Map(0, nullptr, &pData));
            memcpy(pData, desc.InitialData, desc.SizeInBytes);
            pResource->Unmap(0, nullptr);
        };  

        ComPtr<D3D12MA::Allocation> allocation;
        ComPtr<ID3D12Resource> pResource;
        const HRESULT result = allocator->CreateResource(
            &allocationDesc,
            &resourceDesc,
            ToD3D12InitialState(desc.MemoryType),
            nullptr,
            &allocation,
            IID_PPV_ARGS(&pResource));
        if (FAILED(result))
        {
            Core::ErrorCapture::Capture("CreateBuffer: D3D12MA CreateResource failed (" + HrToString(result) + ")");
            return nullptr;
        }

        std::shared_ptr<BufferD3D12> buffer = std::make_shared<BufferD3D12>(
            pResource.Get(), allocation.Get(), desc, m_pDevice.Get());

        if(desc.MemoryType == RHIMemoryHeapType::Default && desc.InitialData != nullptr){ // Need to copy data to Default heap
            // Create the temporary upload staging buffer through D3D12MA.
            D3D12_RESOURCE_DESC uploadResourceDesc = CD3DX12_RESOURCE_DESC::Buffer(
                desc.SizeInBytes, D3D12_RESOURCE_FLAG_NONE);

            D3D12MA::ALLOCATION_DESC uploadAllocationDesc{};
            uploadAllocationDesc.HeapType = D3D12_HEAP_TYPE_UPLOAD;

            ComPtr<D3D12MA::Allocation> uploadAllocation;
            ComPtr<ID3D12Resource> pUploadBuffer;
            ThrowIfFailed(allocator->CreateResource(
                &uploadAllocationDesc,
                &uploadResourceDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,
                &uploadAllocation,
                IID_PPV_ARGS(&pUploadBuffer)));

            // initial data to Upload heap
            InitBufferData(pUploadBuffer);

            BufferDesc uploadDesc = desc;
            uploadDesc.MemoryType = RHIMemoryHeapType::Upload;
            std::shared_ptr<BufferD3D12> uploadBuffer = std::make_shared<BufferD3D12>(
                pUploadBuffer.Get(), uploadAllocation.Get(), uploadDesc, m_pDevice.Get());
            
            auto cmdPool = CreateCommandPool(RHICmdType::Copy);
            auto cmdList = CreateCommandList(cmdPool);
            cmdList->BeginRecording();
            
            // Default resource initial state is COMMON, need to transition to the COPY_DEST
            RHI::BarrierDesc barrier = {};
            barrier.Type                        = RHI::ResourceBarrierType::Transition;
            barrier.ResourceType                = BarrierResourceType::Buffer;
            barrier.Flags                       = RHI::ResourceBarrierFlags::None;
            barrier.Transition.pResource        = buffer.get();
            barrier.Transition.Subresource      = ~0u;  // All subresources
            barrier.Transition.StateBefore      = RHIResourceState::Common;
            barrier.Transition.StateAfter       = RHIResourceState::CopyDest;

            cmdList->ResourceBarrier(1, &barrier);
            
            cmdList->CopyBufferRegion(
                buffer.get(),         // Target: Default heap buffer
                0,                     // Target offset
                uploadBuffer.get(),   // Source: Upload heap buffer
                0,                     // Source offset
                desc.SizeInBytes        // Copy size
            );

            RHI::BarrierDesc finalBarrier = {};
            finalBarrier.Type                        = RHI::ResourceBarrierType::Transition;
            finalBarrier.ResourceType                = BarrierResourceType::Buffer;
            finalBarrier.Flags                       = RHI::ResourceBarrierFlags::None;
            finalBarrier.Transition.pResource        = buffer.get();
            finalBarrier.Transition.Subresource      = ~0u;  // All subresources
            finalBarrier.Transition.StateBefore      = RHIResourceState::CopyDest;
            finalBarrier.Transition.StateAfter       = RHIResourceState::Common;
            cmdList->ResourceBarrier(1, &finalBarrier);
            
            cmdList->EndRecording();
            
            // run command list
            m_CopyQueue.get()->ExecuteCommandLists({cmdList});
            m_CopyQueue.get()->WaitForGPU();
            
            // return buffer
            return buffer;
        }
        else if (desc.MemoryType == RHIMemoryHeapType::Default && desc.InitialData == nullptr)
            Core::InfoCapture::Capture("Note that there's no data in your heap right now. If you want to upload data to this buffer, you'll need to use a temporary buffer.");

        if(desc.MemoryType != RHIMemoryHeapType::Default && desc.InitialData != nullptr){
            // initial data to Upload heap
            InitBufferData(pResource);
        }

        return buffer;
    }
    
    void DeviceD3D12::DeleteBuffer(std::shared_ptr<RHIBuffer>& buffer)
    {
        // Descriptor slot recycling moves to the new allocator.
        
        // Release the buffer resource
        buffer.reset();
    }

    std::shared_ptr<RHITexture> DeviceD3D12::CreateTexture(const TextureDesc& desc, RHIMemoryPool* pool)
    {
        // Validation only, never correction: each rule below is a description that D3D12 would
        // reject at creation, or that would be silently mistranslated and then fail on one
        // backend at draw time. Failing here keeps both backends on the same contract.
        ThrowIf(desc.Format == RHITextureFormat::Unknown, "TextureDesc.Format is Unknown");
        ThrowIf(desc.Width == 0 || desc.Height == 0, "TextureDesc.Width/Height must be non-zero");
        ThrowIf(desc.Usage == TextureUsage::None,
            "TextureDesc.Usage is empty; a texture no one can use is a description bug");

        const bool isDepthFormat    = IsDepthFormat(desc.Format);
        const bool wantsColorTarget = EnumHasAnyFlags(desc.Usage, TextureUsage::RenderTarget);
        const bool wantsDepthTarget = EnumHasAnyFlags(desc.Usage, TextureUsage::DepthStencil);

        ThrowIf(wantsColorTarget && wantsDepthTarget,
            "TextureDesc.Usage cannot request both RenderTarget and DepthStencil; the same resource cannot be both");
        ThrowIf(isDepthFormat && wantsColorTarget,
            "TextureDesc.Usage requests RenderTarget on a depth-stencil format");
        ThrowIf(!isDepthFormat && wantsDepthTarget,
            "TextureDesc.Usage requests DepthStencil on a color format");
        ThrowIf(isDepthFormat && EnumHasAnyFlags(desc.Usage, TextureUsage::UnorderedAccess),
            "TextureDesc.Usage requests UnorderedAccess on a depth-stencil format");
        ThrowIf(IsCompressedFormat(desc.Format) && (wantsColorTarget || wantsDepthTarget),
            "TextureDesc.Usage requests an attachment on a block-compressed format");

        const uint32_t depth       = desc.Depth == 0 ? 1 : desc.Depth;
        const uint32_t mipLevels   = desc.MipLevels == 0 ? 1 : desc.MipLevels;
        const uint32_t arrayLayers = desc.ArrayLayers == 0 ? 1 : desc.ArrayLayers;
        const uint32_t sampleCount = desc.SampleCount == 0 ? 1 : desc.SampleCount;

        ThrowIf(mipLevels > GetMaxTextureMipLevels(desc.Width, desc.Height),
            "TextureDesc.MipLevels exceeds what TextureDesc.Width/Height can hold");
        ThrowIf(!IsPowerOfTwo(sampleCount),
            "TextureDesc.SampleCount must be a power of two (1, 2, 4, 8, ...)");

        // 3D textures have no array layers and cannot be attached: a render target needs a
        // slice index that the public description has no place for.
        if (depth > 1)
        {
            ThrowIf(arrayLayers > 1, "TextureDesc.ArrayLayers must be 1 for a 3D texture");
            ThrowIf(wantsColorTarget || wantsDepthTarget,
                "TextureDesc.Usage requests an attachment on a 3D texture");
            ThrowIf(sampleCount > 1, "TextureDesc.SampleCount must be 1 for a 3D texture");
        }

        if (sampleCount > 1)
        {
            ThrowIf(mipLevels > 1, "TextureDesc.MipLevels must be 1 for a multisampled texture");
            ThrowIf(EnumHasAnyFlags(desc.Usage, TextureUsage::UnorderedAccess),
                "TextureDesc.Usage requests UnorderedAccess on a multisampled texture");
        }

        // D3D12 refuses to create a resource whose initial state its flags do not cover.
        const D3D12_RESOURCE_STATES initialState = ConvertToD3D12State(desc.InitialState);
        ThrowIf(initialState == D3D12_RESOURCE_STATE_RENDER_TARGET && !wantsColorTarget,
            "TextureDesc.InitialState is RenderTarget but TextureDesc.Usage has no RenderTarget");
        ThrowIf((initialState == D3D12_RESOURCE_STATE_DEPTH_WRITE || initialState == D3D12_RESOURCE_STATE_DEPTH_READ)
                && !wantsDepthTarget,
            "TextureDesc.InitialState is a depth-stencil state but TextureDesc.Usage has no DepthStencil");

        D3D12_RESOURCE_FLAGS resourceFlags = D3D12_RESOURCE_FLAG_NONE;
        if (wantsColorTarget)
            resourceFlags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (wantsDepthTarget)
            resourceFlags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        if (EnumHasAnyFlags(desc.Usage, TextureUsage::UnorderedAccess))
            resourceFlags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

        D3D12_RESOURCE_DESC resourceDesc{};
        if (depth > 1)
        {
            resourceDesc = CD3DX12_RESOURCE_DESC::Tex3D(ToDXGIFormat(desc.Format), desc.Width, desc.Height,
                static_cast<UINT16>(depth), static_cast<UINT16>(mipLevels), resourceFlags);
        }
        else
        {
            resourceDesc = CD3DX12_RESOURCE_DESC::Tex2D(ToDXGIFormat(desc.Format), desc.Width, desc.Height,
                static_cast<UINT16>(arrayLayers), static_cast<UINT16>(mipLevels), sampleCount, 0, resourceFlags);
        }

        D3D12MA::Allocator* allocator = SharedD3D12ContextLoacl.Allocator;
        ThrowIf(allocator == nullptr, "D3D12MA allocator is not initialized");

        // Textures are always device-local. An explicit pool must therefore be a Default pool.
        D3D12MA::ALLOCATION_DESC allocationDesc{};
        allocationDesc.ExtraHeapFlags = D3D12_HEAP_FLAG_NONE;
        if (pool != nullptr)
        {
            ThrowIf(pool->GetMemoryHeapType() != RHIMemoryHeapType::Default,
                "CreateTexture: textures require a device-local (Default) memory pool");
            allocationDesc.CustomPool = static_cast<MemoryPoolD3D12*>(pool)->GetPool();

            // Reject a texture larger than the pool block size up front instead of waiting for backend allocation to fail.
            const uint64_t requiredSize = GetTextureSizeInBytes(desc);
            if (pool->GetBlockSize() > 0 && requiredSize > pool->GetBlockSize())
            {
                Core::ErrorCapture::Capture("CreateTexture: required size " + std::to_string(requiredSize) +
                    " bytes exceeds pool block size " + std::to_string(pool->GetBlockSize()) + " bytes");
                return nullptr;
            }
        }
        else
        {
            allocationDesc.HeapType = D3D12_HEAP_TYPE_DEFAULT;
        }

        ComPtr<D3D12MA::Allocation> allocation;
        ComPtr<ID3D12Resource> pResource;
        const HRESULT result = allocator->CreateResource(
            &allocationDesc,
            &resourceDesc,
            initialState,
            nullptr,
            &allocation,
            IID_PPV_ARGS(&pResource));
        if (FAILED(result))
        {
            Core::ErrorCapture::Capture("CreateTexture: D3D12MA CreateResource failed (" + HrToString(result) + ")");
            return nullptr;
        }

        return std::make_shared<TextureD3D12>(pResource.Get(), allocation.Get(), desc);
    }

    void DeviceD3D12::DeleteTexture(std::shared_ptr<RHITexture>& texture)
    {
        if (!texture)
            return;

        // RHITexture carries no bindless handle yet, so there is no descriptor slot to release -
        // the view-creation path that will hand one out is still a stub.
        texture.reset();
    }

    // ==================================================== TextureD3D12
    TextureD3D12::~TextureD3D12()
    {
        // Release the resource before the allocation backing it.
        m_pResource.Reset();
        m_Allocation.Reset();
    }

    // ==================================================== BufferD3D12
    BufferD3D12::~BufferD3D12()
    {
        // Release the resource before the allocation backing it.
        m_pResource.Reset();
        m_Allocation.Reset();
    }

    void* BufferD3D12::Map()
    {
        if (GetMemoryType() == RHIMemoryHeapType::Default)
        {
#if RHI_ENABLE_RESOURCE_INFO
            ThrowErrorMessage("Failed to map default buffer");
#endif
            Core::ErrorCapture::Capture("Failed to map default buffer");
            return nullptr;
        }

        void* pData = nullptr;

        // In DX12, the driver handles cache coherency automatically when you Map the resource.
        // You just need to specify a non-empty readRange (size > 0) to tell the driver which part you intend to read.
        D3D12_RANGE readRange(0, GetMemoryType() == RHIMemoryHeapType::Readback
            ? static_cast<SIZE_T>(GetSize()) : 0);
        HRESULT hr = m_pResource->Map(0, &readRange, &pData);
        if (FAILED(hr))
        {
            return nullptr;
        }
        return pData;
    }

    void BufferD3D12::Unmap()
    {
        if (GetMemoryType() == RHIMemoryHeapType::Default)
        {
#if RHI_ENABLE_RESOURCE_INFO
            ThrowErrorMessage("Failed to unmap default buffer");
#endif
            Core::ErrorCapture::Capture("Failed to unmap default buffer");
            return;
        }

        D3D12_RANGE writeRange(0, 0);
        m_pResource->Unmap(0, &writeRange);
    }

    // ==================================================== TextureD3D12
    uint64_t TextureD3D12::GetSize() const
    {
        return GetTextureSizeInBytes(GetDesc());
    }
}
