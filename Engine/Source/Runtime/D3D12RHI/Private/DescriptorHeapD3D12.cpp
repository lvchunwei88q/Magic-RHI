#include "DescriptorHeapD3D12.h"

#include <CoreMinimal.h>
#include "FormatD3D12.h"

#include <string>

namespace RHI
{
    namespace
    {
        // Records whether a buffer view is raw (Stride 0) or structured, plus its D3D12 element fields.
        // Raw views count 32-bit elements (bytes / 4); structured views count structure elements.
        struct BufferViewLayout
        {
            uint64_t FirstElement = 0;
            uint64_t NumElements = 0;
            uint32_t Stride = 0;
            bool bRaw = true;
        };

        // Validate that the slot belongs to this heap and has the quota type the view needs.
        bool ValidateResourceSlot(const RHIDescriptorHeap* Heap,
                                  const RHIDescriptorSlot& Slot,
                                  RHIDescriptorQuotaType ExpectedType,
                                  const char* FunctionName)
        {
            if (!Slot.IsValid() || Slot.Heap != Heap || Slot.Type != ExpectedType)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": slot does not belong to this heap or has an unexpected descriptor type");
                return false;
            }
            return true;
        }

        // Resolve the native resource of any typed D3D12 buffer.
        ID3D12Resource* GetD3D12BufferResource(const RHIBuffer* Buffer)
        {
            if (Buffer == nullptr)
            {
                return nullptr;
            }

            switch (Buffer->GetMemoryType())
            {
            case RHIMemoryHeapType::Default:
                if (const auto* DxBuffer = dynamic_cast<const DefaultBufferD3D12*>(Buffer))
                {
                    return DxBuffer->GetResource();
                }
                break;
            case RHIMemoryHeapType::Upload:
                if (const auto* DxBuffer = dynamic_cast<const UploadBufferD3D12*>(Buffer))
                {
                    return DxBuffer->GetResource();
                }
                break;
            case RHIMemoryHeapType::Readback:
                if (const auto* DxBuffer = dynamic_cast<const ReadbackBufferD3D12*>(Buffer))
                {
                    return DxBuffer->GetResource();
                }
                break;
            }
            return nullptr;
        }

        // Resolve the byte range of a buffer view; SizeInBytes == 0 means the remaining size.
        bool ResolveBufferViewRange(const char* FunctionName,
                                    const RHIBuffer* Buffer,
                                    uint64_t Offset,
                                    uint64_t SizeInBytes,
                                    uint64_t& OutSizeInBytes)
        {
            if (Buffer == nullptr)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": buffer is null");
                return false;
            }

            const uint64_t BufferSize = Buffer->GetSize();
            if (Offset >= BufferSize)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": offset " + std::to_string(Offset) +
                    " is outside the buffer of " + std::to_string(BufferSize) + " bytes");
                return false;
            }

            const uint64_t Remaining = BufferSize - Offset;
            const uint64_t ResolvedSize = SizeInBytes == 0 ? Remaining : SizeInBytes;
            if (ResolvedSize == 0 || ResolvedSize > Remaining)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": view range [" + std::to_string(Offset) +
                    ", " + std::to_string(Offset + ResolvedSize) + ") exceeds the buffer size " +
                    std::to_string(BufferSize) + " bytes");
                return false;
            }

            OutSizeInBytes = ResolvedSize;
            return true;
        }

        // Validate a buffer view's byte range and convert it to D3D12 FirstElement / NumElements.
        bool ResolveBufferViewLayout(const char* FunctionName,
                                     const RHIBuffer* Buffer,
                                     uint64_t Offset,
                                     uint64_t SizeInBytes,
                                     BufferViewLayout& OutLayout)
        {
            uint64_t ResolvedSize = 0;
            if (!ResolveBufferViewRange(FunctionName, Buffer, Offset, SizeInBytes, ResolvedSize))
            {
                return false;
            }

            const uint32_t Stride = Buffer->GetStride();
            if (Stride == 0)
            {
                if ((Offset % 4) != 0 || (ResolvedSize % 4) != 0)
                {
                    Core::ErrorCapture::Capture(std::string(FunctionName) +
                        ": raw buffer view offset and size must be multiples of 4 bytes");
                    return false;
                }
                const uint64_t FirstElement = Offset / 4;
                const uint64_t NumElements = ResolvedSize / 4;
                if (FirstElement > UINT32_MAX || NumElements > UINT32_MAX)
                {
                    Core::ErrorCapture::Capture(std::string(FunctionName) +
                        ": raw buffer view element index or count exceeds the D3D12 descriptor limit");
                    return false;
                }
                OutLayout = {FirstElement, NumElements, 0, true};
                return true;
            }

            if ((Stride % 4) != 0)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": structured buffer stride must be a multiple of 4 bytes");
                return false;
            }
            if ((Offset % Stride) != 0 || (ResolvedSize % Stride) != 0)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": structured buffer view offset and size must be multiples of the structure stride");
                return false;
            }

            const uint64_t FirstElement = Offset / Stride;
            const uint64_t NumElements = ResolvedSize / Stride;
            if (FirstElement > UINT32_MAX || NumElements > UINT32_MAX)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": structured buffer view element index or count exceeds the D3D12 descriptor limit");
                return false;
            }
            OutLayout = {FirstElement, NumElements, Stride, false};
            return true;
        }

        // 校验纹理视图需要的 Usage 标志，解析显式子资源范围，并把最终格式转换为 DXGI 格式。
        bool ValidateTextureView(const char* FunctionName,
                                 const RHITexture* Texture,
                                 TextureUsage RequiredUsage,
                                 const TextureViewDesc& ViewDesc,
                                 bool bSingleMipView,
                                 ResolvedTextureViewDesc& OutResolved,
                                 DXGI_FORMAT& OutFormat)
        {
            if (Texture == nullptr)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": texture is null");
                return false;
            }
            if (!EnumHasAnyFlags(Texture->GetDesc().Usage, RequiredUsage))
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) +
                    ": texture was not created with the usage flag required by this view");
                return false;
            }

            std::string ViewError;
            if (!ResolveTextureViewDesc(Texture->GetDesc(), ViewDesc, bSingleMipView, OutResolved, ViewError))
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": " + ViewError);
                return false;
            }

            OutFormat = ToDXGIFormat(OutResolved.Format);
            if (OutFormat == DXGI_FORMAT_UNKNOWN)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": view format has no DXGI equivalent");
                return false;
            }
            return true;
        }

        // 根据显式视图描述填写纹理 SRV。
        void FillTextureSRVDesc(const ResolvedTextureViewDesc& View, DXGI_FORMAT Format,
                                D3D12_SHADER_RESOURCE_VIEW_DESC& OutDesc)
        {
            OutDesc = {};
            OutDesc.Format = Format;
            OutDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;

            switch (View.ViewType)
            {
            case TextureViewType::Texture2D:
                OutDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
                OutDesc.Texture2D.MostDetailedMip = View.BaseMipLevel;
                OutDesc.Texture2D.MipLevels = View.MipLevelCount;
                break;
            case TextureViewType::Texture2DArray:
                OutDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
                OutDesc.Texture2DArray.MostDetailedMip = View.BaseMipLevel;
                OutDesc.Texture2DArray.MipLevels = View.MipLevelCount;
                OutDesc.Texture2DArray.FirstArraySlice = View.BaseArrayLayer;
                OutDesc.Texture2DArray.ArraySize = View.ArrayLayerCount;
                break;
            case TextureViewType::Texture2DMS:
                OutDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DMS;
                break;
            case TextureViewType::Texture2DMSArray:
                OutDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DMSARRAY;
                OutDesc.Texture2DMSArray.FirstArraySlice = View.BaseArrayLayer;
                OutDesc.Texture2DMSArray.ArraySize = View.ArrayLayerCount;
                break;
            case TextureViewType::Texture3D:
                OutDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
                OutDesc.Texture3D.MostDetailedMip = View.BaseMipLevel;
                OutDesc.Texture3D.MipLevels = View.MipLevelCount;
                break;
            }
        }

        // 根据显式视图描述填写纹理 UAV。D3D12 UAV 只寻址一个 mip slice，
        // 因此解析后的描述里 MipLevelCount 始终为 1。
        void FillTextureUAVDesc(const ResolvedTextureViewDesc& View, DXGI_FORMAT Format,
                                uint32_t Depth, D3D12_UNORDERED_ACCESS_VIEW_DESC& OutDesc)
        {
            OutDesc = {};
            OutDesc.Format = Format;

            switch (View.ViewType)
            {
            case TextureViewType::Texture2D:
                OutDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
                OutDesc.Texture2D.MipSlice = View.BaseMipLevel;
                break;
            case TextureViewType::Texture2DArray:
                OutDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
                OutDesc.Texture2DArray.MipSlice = View.BaseMipLevel;
                OutDesc.Texture2DArray.FirstArraySlice = View.BaseArrayLayer;
                OutDesc.Texture2DArray.ArraySize = View.ArrayLayerCount;
                break;
            case TextureViewType::Texture3D:
                OutDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE3D;
                OutDesc.Texture3D.MipSlice = View.BaseMipLevel;
                OutDesc.Texture3D.FirstWSlice = 0;
                OutDesc.Texture3D.WSize = Depth;
                break;
            default:
                break;
            }
        }

        D3D12_DESCRIPTOR_HEAP_DESC MakeShaderVisibleHeapDesc(D3D12_DESCRIPTOR_HEAP_TYPE InType, UINT InCount)
        {
            D3D12_DESCRIPTOR_HEAP_DESC Desc{};
            Desc.Type = InType;
            Desc.NumDescriptors = InCount;
            Desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            Desc.NodeMask = 0;
            return Desc;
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
    }

    DescriptorHeapD3D12::DescriptorHeapD3D12(ID3D12Device* InDevice, const DescriptorPoolCreateInfo& InCreateInfo)
        : RHIDescriptorHeap(InCreateInfo)
        , m_Device(InDevice)
    {
        ThrowIf(InDevice == nullptr, "DescriptorHeapD3D12 requires a valid ID3D12Device");

        constexpr uint32_t QuotaCount = static_cast<uint32_t>(RHIDescriptorQuotaType::Count);

        // Count the quota of each type (the base class guarantees each type appears only once).
        std::array<uint32_t, QuotaCount> Counts{};
        for (const DescriptorPoolSize& Size : GetPoolSizes())
        {
            const uint32_t TypeIndex = static_cast<uint32_t>(Size.Type);
            if (TypeIndex < QuotaCount)
            {
                Counts[TypeIndex] += Size.DescriptorCount;
            }
        }

        // Lay out regions in quota type order: Sampler goes to the sampler heap, all other types go to the resource heap in turn.
        UINT ResourceCount = 0;
        UINT SamplerCount = 0;
        for (uint32_t TypeIndex = 0; TypeIndex < QuotaCount; ++TypeIndex)
        {
            if (Counts[TypeIndex] == 0)
            {
                continue;
            }

            if (static_cast<RHIDescriptorQuotaType>(TypeIndex) == RHIDescriptorQuotaType::Sampler)
            {
                m_Regions[TypeIndex] = {DescriptorHeapTypeD3D12::SamplerHeap, SamplerCount, Counts[TypeIndex]};
                SamplerCount += Counts[TypeIndex];
            }
            else
            {
                // Sampled/storage images, texel buffers and uniform/storage
                // buffers all map to CBV/SRV/UAV descriptors in one heap.
                m_Regions[TypeIndex] = {DescriptorHeapTypeD3D12::ResourceHeap, ResourceCount, Counts[TypeIndex]};
                ResourceCount += Counts[TypeIndex];
            }
        }

        if (ResourceCount == 0 && SamplerCount == 0)
        {
            ThrowErrorMessage("DescriptorHeapD3D12: empty quota, at least one Resource (CBV/SRV/UAV) or Sampler entry is required");
        }

        if (ResourceCount > 0)
        {
            const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc =
                MakeShaderVisibleHeapDesc(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, ResourceCount);

            ThrowIfFailed(InDevice->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(&m_ResourceHeap)));

            m_ResourceDescriptorStride =
                InDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

            // Mark the resource heap type.
            m_HeapType |= DescriptorHeapTypeD3D12::ResourceHeap;
        }

        if (SamplerCount > 0)
        {
            const D3D12_DESCRIPTOR_HEAP_DESC HeapDesc =
                MakeShaderVisibleHeapDesc(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, SamplerCount);

            ThrowIfFailed(InDevice->CreateDescriptorHeap(&HeapDesc, IID_PPV_ARGS(&m_SamplerHeap)));

            m_SamplerDescriptorStride =
                InDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

            // Mark the sampler heap type.
            m_HeapType |= DescriptorHeapTypeD3D12::SamplerHeap;
        }
    }

    DescriptorHeapD3D12::~DescriptorHeapD3D12() = default;

    DescriptorRegionD3D12 DescriptorHeapD3D12::GetRegion(RHIDescriptorQuotaType Type) const
    {
        const uint32_t TypeIndex = static_cast<uint32_t>(Type);
        if (TypeIndex >= static_cast<uint32_t>(RHIDescriptorQuotaType::Count))
        {
            return DescriptorRegionD3D12{};
        }
        return m_Regions[TypeIndex];
    }

    D3D12_CPU_DESCRIPTOR_HANDLE DescriptorHeapD3D12::GetCPUHandle(const RHIDescriptorSlot& Slot) const
    {
        ID3D12DescriptorHeap* Heap = nullptr;
        uint32_t HeapIndex = 0;
        UINT DescriptorStride = 0;
        if (!ResolveSlot(Slot, Heap, HeapIndex, DescriptorStride))
        {
            return D3D12_CPU_DESCRIPTOR_HANDLE{};
        }

        D3D12_CPU_DESCRIPTOR_HANDLE Handle = Heap->GetCPUDescriptorHandleForHeapStart();
        Handle.ptr += static_cast<SIZE_T>(HeapIndex) * DescriptorStride;
        return Handle;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE DescriptorHeapD3D12::GetGPUHandle(const RHIDescriptorSlot& Slot) const
    {
        ID3D12DescriptorHeap* Heap = nullptr;
        uint32_t HeapIndex = 0;
        UINT DescriptorStride = 0;
        if (!ResolveSlot(Slot, Heap, HeapIndex, DescriptorStride))
        {
            return D3D12_GPU_DESCRIPTOR_HANDLE{};
        }

        D3D12_GPU_DESCRIPTOR_HANDLE Handle = Heap->GetGPUDescriptorHandleForHeapStart();
        Handle.ptr += static_cast<UINT64>(HeapIndex) * DescriptorStride;
        return Handle;
    }

    bool DescriptorHeapD3D12::ResolveSlot(const RHIDescriptorSlot& Slot,
                                          ID3D12DescriptorHeap*& OutHeap,
                                          uint32_t& OutHeapIndex,
                                          UINT& OutDescriptorStride) const
    {
        OutHeap = nullptr;
        OutHeapIndex = 0;
        OutDescriptorStride = 0;

        if (!Slot.IsValid() || Slot.Heap != static_cast<const RHIDescriptorHeap*>(this))
        {
            return false;
        }

        const DescriptorRegionD3D12 Region = GetRegion(Slot.Type);
        if (!Region.IsValid() || Slot.Index >= Region.Count)
        {
            return false;
        }

        if (Region.HeapType == DescriptorHeapTypeD3D12::SamplerHeap)
        {
            OutHeap = m_SamplerHeap.Get();
            OutDescriptorStride = m_SamplerDescriptorStride;
        }
        else if (Region.HeapType == DescriptorHeapTypeD3D12::ResourceHeap)
        {
            OutHeap = m_ResourceHeap.Get();
            OutDescriptorStride = m_ResourceDescriptorStride;
        }

        if (OutHeap == nullptr)
        {
            return false;
        }

        OutHeapIndex = Region.Offset + Slot.Index;
        return true;
    }

    bool DescriptorHeapD3D12::CreateConstantBufferView(const RHIDescriptorSlot& Slot, const ConstantBufferViewDesc& Desc)
    {
        constexpr const char* FunctionName = "CreateConstantBufferView";
        if (m_Device == nullptr ||
            !ValidateResourceSlot(this, Slot, RHIDescriptorQuotaType::UniformBuffer, FunctionName))
        {
            return false;
        }

        ID3D12Resource* DxResource = GetD3D12BufferResource(Desc.Buffer);
        if (DxResource == nullptr)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) + ": buffer is null or not a D3D12 buffer");
            return false;
        }

        uint64_t ResolvedSize = 0;
        if (!ResolveBufferViewRange(FunctionName, Desc.Buffer, Desc.Offset, Desc.SizeInBytes, ResolvedSize))
        {
            return false;
        }
        if ((Desc.Offset % 256) != 0 || (ResolvedSize % 256) != 0)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": constant buffer view offset and size must be multiples of 256 bytes");
            return false;
        }
        if (ResolvedSize > UINT32_MAX)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": constant buffer view size exceeds the D3D12 descriptor limit of 4 GiB");
            return false;
        }

        const D3D12_CPU_DESCRIPTOR_HANDLE Handle = GetCPUHandle(Slot);
        if (Handle.ptr == 0)
        {
            return false;
        }

        D3D12_CONSTANT_BUFFER_VIEW_DESC ViewDesc{};
        ViewDesc.BufferLocation = DxResource->GetGPUVirtualAddress() + Desc.Offset;
        ViewDesc.SizeInBytes = static_cast<UINT>(ResolvedSize);
        m_Device->CreateConstantBufferView(&ViewDesc, Handle);
        return true;
    }

    bool DescriptorHeapD3D12::CreateShaderResourceView(const RHIDescriptorSlot& Slot, const ShaderResourceViewDesc& Desc)
    {
        constexpr const char* FunctionName = "CreateShaderResourceView";
        if (m_Device == nullptr)
        {
            return false;
        }

        const bool bHasBuffer = Desc.Buffer != nullptr;
        const bool bHasTexture = Desc.Texture != nullptr;
        if (bHasBuffer == bHasTexture)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": ShaderResourceViewDesc must set exactly one of Buffer or Texture");
            return false;
        }

        const RHIDescriptorQuotaType ExpectedType =
            bHasBuffer ? RHIDescriptorQuotaType::StorageBuffer : RHIDescriptorQuotaType::SampledImage;
        if (!ValidateResourceSlot(this, Slot, ExpectedType, FunctionName))
        {
            return false;
        }

        const D3D12_CPU_DESCRIPTOR_HANDLE Handle = GetCPUHandle(Slot);
        if (Handle.ptr == 0)
        {
            return false;
        }

        if (bHasBuffer)
        {
            ID3D12Resource* DxResource = GetD3D12BufferResource(Desc.Buffer);
            if (DxResource == nullptr)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": buffer is not a D3D12 buffer");
                return false;
            }

            BufferViewLayout Layout{};
            if (!ResolveBufferViewLayout(FunctionName, Desc.Buffer, Desc.Offset, Desc.SizeInBytes, Layout))
            {
                return false;
            }

            D3D12_SHADER_RESOURCE_VIEW_DESC ViewDesc{};
            // D3D12 requires R32_TYPELESS as the format of raw buffer views.
            ViewDesc.Format = Layout.bRaw ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_UNKNOWN;
            ViewDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
            ViewDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            ViewDesc.Buffer.FirstElement = Layout.FirstElement;
            ViewDesc.Buffer.NumElements = static_cast<UINT>(Layout.NumElements);
            ViewDesc.Buffer.StructureByteStride = Layout.Stride;
            ViewDesc.Buffer.Flags = Layout.bRaw ? D3D12_BUFFER_SRV_FLAG_RAW : D3D12_BUFFER_SRV_FLAG_NONE;
            m_Device->CreateShaderResourceView(DxResource, &ViewDesc, Handle);
            return true;
        }

        const TextureD3D12* DxTexture = SafeCast<TextureD3D12>(Desc.Texture);
        if (DxTexture == nullptr || DxTexture->GetResource() == nullptr)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) + ": texture is not a D3D12 texture");
            return false;
        }

        DXGI_FORMAT Format = DXGI_FORMAT_UNKNOWN;
        ResolvedTextureViewDesc ResolvedView{};
        if (!ValidateTextureView(FunctionName, DxTexture, TextureUsage::ShaderResource,
                                 Desc.TextureView, false, ResolvedView, Format))
        {
            return false;
        }

        D3D12_SHADER_RESOURCE_VIEW_DESC ViewDesc{};
        FillTextureSRVDesc(ResolvedView, Format, ViewDesc);
        m_Device->CreateShaderResourceView(DxTexture->GetResource(), &ViewDesc, Handle);
        return true;
    }

    bool DescriptorHeapD3D12::CreateUnorderedAccessView(const RHIDescriptorSlot& Slot, const UnorderedAccessViewDesc& Desc)
    {
        constexpr const char* FunctionName = "CreateUnorderedAccessView";
        if (m_Device == nullptr)
        {
            return false;
        }

        const bool bHasBuffer = Desc.Buffer != nullptr;
        const bool bHasTexture = Desc.Texture != nullptr;
        if (bHasBuffer == bHasTexture)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": UnorderedAccessViewDesc must set exactly one of Buffer or Texture");
            return false;
        }

        const RHIDescriptorQuotaType ExpectedType =
            bHasBuffer ? RHIDescriptorQuotaType::StorageBuffer : RHIDescriptorQuotaType::StorageImage;
        if (!ValidateResourceSlot(this, Slot, ExpectedType, FunctionName))
        {
            return false;
        }

        const D3D12_CPU_DESCRIPTOR_HANDLE Handle = GetCPUHandle(Slot);
        if (Handle.ptr == 0)
        {
            return false;
        }

        if (bHasBuffer)
        {
            ID3D12Resource* DxResource = GetD3D12BufferResource(Desc.Buffer);
            if (DxResource == nullptr)
            {
                Core::ErrorCapture::Capture(std::string(FunctionName) + ": buffer is not a D3D12 buffer");
                return false;
            }

            BufferViewLayout Layout{};
            if (!ResolveBufferViewLayout(FunctionName, Desc.Buffer, Desc.Offset, Desc.SizeInBytes, Layout))
            {
                return false;
            }

            D3D12_UNORDERED_ACCESS_VIEW_DESC ViewDesc{};
            // D3D12 requires R32_TYPELESS as the format of raw buffer views.
            ViewDesc.Format = Layout.bRaw ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_UNKNOWN;
            ViewDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
            ViewDesc.Buffer.FirstElement = Layout.FirstElement;
            ViewDesc.Buffer.NumElements = static_cast<UINT>(Layout.NumElements);
            ViewDesc.Buffer.StructureByteStride = Layout.Stride;
            ViewDesc.Buffer.Flags = Layout.bRaw ? D3D12_BUFFER_UAV_FLAG_RAW : D3D12_BUFFER_UAV_FLAG_NONE;
            m_Device->CreateUnorderedAccessView(DxResource, nullptr, &ViewDesc, Handle);
            return true;
        }

        const TextureD3D12* DxTexture = SafeCast<TextureD3D12>(Desc.Texture);
        if (DxTexture == nullptr || DxTexture->GetResource() == nullptr)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) + ": texture is not a D3D12 texture");
            return false;
        }

        DXGI_FORMAT Format = DXGI_FORMAT_UNKNOWN;
        ResolvedTextureViewDesc ResolvedView{};
        if (!ValidateTextureView(FunctionName, DxTexture, TextureUsage::UnorderedAccess,
                                 Desc.TextureView, true, ResolvedView, Format))
        {
            return false;
        }
        if (ResolvedView.ViewType == TextureViewType::Texture2DMS ||
            ResolvedView.ViewType == TextureViewType::Texture2DMSArray)
        {
            Core::ErrorCapture::Capture(std::string(FunctionName) +
                ": D3D12 unordered access views cannot address a multisampled texture");
            return false;
        }

        D3D12_UNORDERED_ACCESS_VIEW_DESC ViewDesc{};
        const TextureDesc DxDesc = DxTexture->GetDesc();
        const uint32_t Depth = DxDesc.Depth == 0 ? 1 : DxDesc.Depth;
        FillTextureUAVDesc(ResolvedView, Format, Depth, ViewDesc);
        m_Device->CreateUnorderedAccessView(DxTexture->GetResource(), nullptr, &ViewDesc, Handle);
        return true;
    }

    bool DescriptorHeapD3D12::CreateSampler(const RHIDescriptorSlot& Slot, const SamplerStateDesc& Desc)
    {
        if (m_Device == nullptr || !Slot.IsValid() || Slot.Heap != this || Slot.Type != RHIDescriptorQuotaType::Sampler)
        {
            return false;
        }

        const D3D12_CPU_DESCRIPTOR_HANDLE Handle = GetCPUHandle(Slot);
        if (Handle.ptr == 0)
        {
            return false;
        }

        ThrowIf(Desc.MaxAnisotropy < 1 || Desc.MaxAnisotropy > 16,
            "CreateSampler: MaxAnisotropy must be in [1, 16]");
        ThrowIf(Desc.MinLOD > Desc.MaxLOD,
            "CreateSampler: MinLOD must not exceed MaxLOD");

        D3D12_SAMPLER_DESC SamplerDesc{};
        SamplerDesc.Filter = ConvertFilter(Desc.Filter);
        SamplerDesc.AddressU = ConvertAddressMode(Desc.AddressU);
        SamplerDesc.AddressV = ConvertAddressMode(Desc.AddressV);
        SamplerDesc.AddressW = ConvertAddressMode(Desc.AddressW);
        SamplerDesc.MipLODBias = Desc.MipLODBias;
        SamplerDesc.MaxAnisotropy = Desc.MaxAnisotropy;
        SamplerDesc.ComparisonFunc = ConvertComparisonFunc(Desc.ComparisonFunc);
        SamplerDesc.BorderColor[0] = Desc.BorderColor[0];
        SamplerDesc.BorderColor[1] = Desc.BorderColor[1];
        SamplerDesc.BorderColor[2] = Desc.BorderColor[2];
        SamplerDesc.BorderColor[3] = Desc.BorderColor[3];
        SamplerDesc.MinLOD = Desc.MinLOD;
        SamplerDesc.MaxLOD = Desc.MaxLOD;

        m_Device->CreateSampler(&SamplerDesc, Handle);
        return true;
    }
}
