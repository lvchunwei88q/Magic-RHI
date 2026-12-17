#pragma once

#include "Common/RHI_API.h"
#include "Common/RHIConfig.h"
#include "Common/RHITypes.h"
#include "Common/RHIDefinitions.h"
#include <Common/Checker.h>
#include <string>
#include <memory>
#include <vector>

namespace RHI
{  
    /**
     * @brief Aligns a value up to the specified alignment.
     * @param Value
     * @param Alignment
     * @return
     */
    inline uint64_t AlignUp(uint64_t Value, uint64_t Alignment)
    {
        return (Value + Alignment - 1) & ~(Alignment - 1);
    }

    /**
     * @brief Aligns a value down to the specified alignment.
     * @param Value
     * @param Alignment
     * @return
     */
    inline uint64_t AlignDown(uint64_t Value, uint64_t Alignment)
    {
        return Value & ~(Alignment - 1);
    }

    /**
     * @brief GPU VRAM allocation descriptor.
     */
    struct GPUVRamAllocation 
    {
        /**
         * @brief
         */
        GPUVRamAllocation() = default;
        /**
         * @brief
         * @param InAllocationStart
         * @param InAllocationSize
         */
        GPUVRamAllocation(uint64_t InAllocationStart, uint64_t InAllocationSize)
            : AllocationStart(InAllocationStart)
            , AllocationSize(InAllocationSize)
        {
        }

        /**
         * @brief
         * @return
         */
        bool IsValid() const { return AllocationSize > 0; }
        
        // in bytes
        uint64_t AllocationStart{};
        // in bytes
        uint64_t AllocationSize{};
    };

    /**
     * @brief The base type of RHI resources.
     * We'll leave the issue of ownership to the actual implementation to decide; we won't enforce an ownership model here.
     */
    class RHI_API RHIResource
    {
    public:
        /**
         * @brief
         * @param InType
         */
        explicit RHIResource(RHIResourceType InType) : Type(InType) {}
        /**
         * @brief
         */
        virtual ~RHIResource() = default;

        /**
         * @brief
         * @param other
         */
        RHIResource(const RHIResource& other) = delete;
        /**
         * @brief
         * @param other
         * @return
         */
        RHIResource& operator=(const RHIResource& other) = delete;

        /**
         * @brief
         * @return
         */
        RHIResourceType GetType() const { return Type; }
        // We probably shouldn’t provide an interface to access resources here because this class itself is a resource.
        //virtual void* GetResource() const { return nullptr; } 

    protected:
        RHIResourceType Type;
    };

    /**
     * @brief Descriptor heap / pool.
     */
    class RHI_API RHIDescriptorHeap : public RHIResource
    {
    public:
        RHIDescriptorHeap();

        /**
         * @brief Build the pool capacity from a creation descriptor.
         *        The per-type sizes are copied so the heap owns its quota table.
         */
        explicit RHIDescriptorHeap(const DescriptorPoolCreateInfo& InCreateInfo);

        virtual ~RHIDescriptorHeap() = default;

        /** Maximum number of descriptor sets allocatable from this pool. */
        uint32_t GetMaxSets() const { return MaxSets; }

        /** Number of per-type DescriptorPoolSize entries. */
        uint32_t GetPoolSizeCount() const { return static_cast<uint32_t>(PoolSizes.size()); }

        /** Per-type descriptor quotas. */
        const std::vector<DescriptorPoolSize>& GetPoolSizes() const { return PoolSizes; }

        /**
         * @brief Total number of descriptors across all quota types.
         *        This is the sum of DescriptorPoolSize::DescriptorCount; it is
         *        independent of MaxSets, which limits descriptor-set count.
         */
        uint32_t GetTotalDescriptorCount() const;

        /** Remaining quotas, one entry per type, in the same order as GetPoolSizes(). */
        const std::vector<DescriptorPoolSize>& GetRemainingPoolSizes() const
        {
            return RemainingPoolSizes;
        }

        /**
         * @brief Get the remaining capacity of one descriptor type.
         *        Returns count 0 when the type has no quota in this pool.
         */
        DescriptorPoolSize GetRemainingPoolSize(RHIDescriptorQuotaType Type) const;

        /**
         * @brief Update the remaining capacity of one descriptor type.
         * @param Type   Descriptor quota type.
         * @param Delta  Negative consumes descriptors (allocation), positive
         *               restores them (free). Restoration is clamped to the total
         *               quota; consumption that would go below zero is rejected
         *               without changing the state.
         * @return true if the type exists and the update was applied.
         */
        bool UpdateRemainingCapacity(RHIDescriptorQuotaType Type, int64_t Delta);

    protected:
        // Maximum number of descriptor sets (VkDescriptorPoolCreateInfo::maxSets).
        uint32_t MaxSets = 0;

        // Owned per-type quotas (VkDescriptorPoolCreateInfo::pPoolSizes).
        std::vector<DescriptorPoolSize> PoolSizes;

        // Remaining allocatable descriptors per type, initialized from PoolSizes.
        std::vector<DescriptorPoolSize> RemainingPoolSizes;
    };

    //
    // State blocks
    //

    /**
     * @brief Sampler state descriptor.
     */
    struct SamplerStateDesc
    {
        SamplerFilter Filter = SamplerFilter::Bilinear;
        SamplerAddressMode AddressU = SamplerAddressMode::Wrap;
        SamplerAddressMode AddressV = SamplerAddressMode::Wrap;
        SamplerAddressMode AddressW = SamplerAddressMode::Wrap;
        float MipLODBias = 0.0f;
        uint32_t MaxAnisotropy = 1;
        RHICompareFunc ComparisonFunc = RHICompareFunc::Never;
        float BorderColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float MinLOD = 0.0f;
        float MaxLOD = 3.402823466e+38f;
    };

    class RHI_API RHISamplerState : public RHIResource 
    {
    public:
        RHISamplerState()
            : RHIResource(RRT_SamplerState) {}
        /**
         * @brief
         */
        virtual ~RHISamplerState() = default;
        
        /**
         * @brief
         * @return
         */
        virtual bool IsImmutable() const { return false; }
    };

    //
    // Buffers
    //

    /**
     * @brief
     */
    struct BufferDesc
    {
        uint64_t SizeInBytes = 0;
        uint32_t Stride = 0;
        void* InitialData = nullptr;
        // Buffer heap type.
        BufferHeapType HeapType = BufferHeapType::Default; // CPU 不可访问 默认
        BufferBindFlag BindFlags = BufferBindFlag::None;
    };

    class RHI_API RHIBuffer : public RHIResource
    {
    public:
        /**
         * @brief
         * @param InDesc
         * @param InType
         */
        RHIBuffer(const BufferDesc& InDesc, RHIResourceType InType)
            : RHIResource(InType)
            , SizeInBytes(InDesc.SizeInBytes)
            , Stride(InDesc.Stride)
            , HeapType(InDesc.HeapType)
        {
        }
        /**
         * @brief
         */
        virtual ~RHIBuffer() = default;

        /**
         * @brief
         * @return
         */
        virtual uint64_t GetSize() const { return SizeInBytes; }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetStride() const { return Stride; }   
        /**
         * @brief
         * @return
         */
        virtual BufferHeapType GetHeapType() const { return HeapType; }

        /**
         * @brief
         * @return
         */
        virtual void* Map() = 0;
        /**
         * @brief
         */
        virtual void Unmap() = 0;

    protected:
        uint64_t SizeInBytes;
        uint32_t Stride;
        BufferHeapType HeapType;
    };

    using RHIVertexBuffer = RHIBuffer;
    using RHIIndexBuffer = RHIBuffer;
    using RHIConstantBuffer = RHIBuffer;
    using RHIStorageBuffer = RHIBuffer;

    // 前向声明和占位符类
    class RHI_API RHIVertexShader : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIVertexShader() : RHIResource(RRT_VertexShader) {}
        /**
         * @brief
         */
        virtual ~RHIVertexShader() = default;
    };

    class RHI_API RHIPixelShader : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIPixelShader() : RHIResource(RRT_PixelShader) {}
        /**
         * @brief
         */
        virtual ~RHIPixelShader() = default;
    };

    class RHI_API RHIGeometryShader : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIGeometryShader() : RHIResource(RRT_GeometryShader) {}
        /**
         * @brief
         */
        virtual ~RHIGeometryShader() = default;
    };

    class RHI_API RHIHullShader : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIHullShader() : RHIResource(RRT_None) {}
        /**
         * @brief
         */
        virtual ~RHIHullShader() = default;
    };

    class RHI_API RHIDomainShader : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIDomainShader() : RHIResource(RRT_None) {}
        /**
         * @brief
         */
        virtual ~RHIDomainShader() = default;
    };

    class RHI_API RHIComputeShader : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIComputeShader() : RHIResource(RRT_ComputeShader) {}
        /**
         * @brief
         */
        virtual ~RHIComputeShader() = default;
    };

    class RHI_API RHITexture : public RHIResource
    {
    public:
        /**
         * @brief
         * @param InDesc
         */
        RHITexture(const TextureDesc& InDesc) : RHIResource(RRT_Texture), m_Desc(InDesc) {}
        /**
         * @brief
         */
        RHITexture() : RHIResource(RRT_Texture) {}
        /**
         * @brief
         */
        virtual ~RHITexture() = default;

        /**
         * @brief
         * @return
         */
        virtual uint64_t GetSize()              const = 0;
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetWidth()             const { return m_Desc.Width;        }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetHeight()            const { return m_Desc.Height;       }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetDepth()             const { return m_Desc.Depth;        }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetMipLevels()         const { return m_Desc.MipLevels;    }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetArrayLayers()       const { return m_Desc.ArrayLayers;  }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetSampleCount()       const { return m_Desc.SampleCount;  }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetSampleQuality()     const { return m_Desc.SampleQuality;}
        /**
         * @brief
         * @return
         */
        virtual RHITextureFormat GetFormat()    const { return m_Desc.Format;       }
        /**
         * @brief
         * @return
         */
        virtual uint32_t GetFlags()             const { return m_Desc.Flags;        }
        /**
         * @brief
         * @return
         */
        virtual TextureDesc GetDesc()           const { return m_Desc;              }

    private:
        TextureDesc m_Desc;
    };

    class RHI_API RHIConstantBufferView : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIConstantBufferView() : RHIResource(RRT_ConstantBufferView) {}

        /**
         * @brief
         * @return
         */
        virtual uint64_t GetGPUVirtualAddress() const = 0;
    };

    class RHI_API RHIShaderResourceView : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIShaderResourceView() : RHIResource(RRT_ShaderResourceView) {}

        /**
         * @brief
         * @return
         */
        virtual uint64_t GetGPUVirtualAddress() const = 0;
    };

    class RHI_API RHIUnorderedAccessView : public RHIResource
    {
    public:
        /**
         * @brief
         */
        RHIUnorderedAccessView() : RHIResource(RRT_UnorderedAccessView) {}

        /**
         * @brief
         * @return
         */
        virtual uint64_t GetGPUVirtualAddress() const = 0;
    };

    class RHI_API RHIRenderTargetView : public RHIResource
    {
    public:
        /**
         * @brief A render target view always knows the extent of the area it addresses.
         *
         * The size is mandatory: a view created without it cannot validate a render area, cannot
         * check that MRT attachments agree, and cannot describe itself to the caller. Both
         * backends take it from the texture description they were created from.
         *
         * @param InWidth  Width of the viewed subresource, in pixels
         * @param InHeight Height of the viewed subresource, in pixels
         * @param bInSwapChainBackBuffer True when the view wraps a swap chain back buffer
         */
        RHIRenderTargetView(uint32_t InWidth, uint32_t InHeight, bool bInSwapChainBackBuffer = false)
            : RHIResource(RRT_RenderTargetView), m_Width(InWidth), m_Height(InHeight)
            , m_bSwapChainBackBuffer(bInSwapChainBackBuffer) {}
        /**
         * @brief
         */
        virtual ~RHIRenderTargetView() = default;

        /**
         * @brief
         * @return Width of the viewed subresource, in pixels
         */
        uint32_t GetWidth()  const { return m_Width;  }
        /**
         * @brief
         * @return Height of the viewed subresource, in pixels
         */
        uint32_t GetHeight() const { return m_Height; }
        /**
         * @brief Whether this view addresses a swap chain back buffer.
         *
         * A back buffer's contents are undefined after acquire, so a load operation of Load cannot
         * mean "keep what the previous frame left there". BeginRendering uses this to reject that
         * combination instead of letting the two backends diverge: D3D12 would keep the contents,
         * Vulkan would not.
         */
        bool IsSwapChainBackBuffer() const { return m_bSwapChainBackBuffer; }

    private:
        uint32_t m_Width;
        uint32_t m_Height;
        bool m_bSwapChainBackBuffer;
    };

    class RHI_API RHIDepthStencilView : public RHIResource
    {
    public:
        /**
         * @brief A depth-stencil view always knows the extent of the area it addresses.
         *
         * Same rule as RHIRenderTargetView: the size is mandatory so that the backend can check
         * depth-stencil extent against the color attachments instead of silently rendering into
         * a mismatched region.
         *
         * @param InWidth  Width of the viewed subresource, in pixels
         * @param InHeight Height of the viewed subresource, in pixels
         */
        RHIDepthStencilView(uint32_t InWidth, uint32_t InHeight)
            : RHIResource(RRT_DepthStencilView), m_Width(InWidth), m_Height(InHeight) {}
        /**
         * @brief
         */
        virtual ~RHIDepthStencilView() = default;

        /**
         * @brief
         * @return Width of the viewed subresource, in pixels
         */
        uint32_t GetWidth()  const { return m_Width;  }
        /**
         * @brief
         * @return Height of the viewed subresource, in pixels
         */
        uint32_t GetHeight() const { return m_Height; }

    private:
        uint32_t m_Width;
        uint32_t m_Height;
    };
} // namespace RHI
