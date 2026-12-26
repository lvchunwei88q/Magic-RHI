#pragma once

#include "Common/RHI_API.h"
#include "Common/RHIConfig.h"
#include "Common/RHITextureFormat.h"
#include "Common/RHIResourceState.h"
#include "Common/RHIDefinitions.h"
#include <Utilities/EnumClassFlags.h>
#include "Common/RHIResourceBase.h"
#include "RHIMemoryPool.h" // RHIMemoryHeapType used by BufferDesc/RHIBuffer
#include <Common/Checker.h>
#include <limits>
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

    //
    // Buffers
    //

    /**
     * @brief
     */
    enum class BufferBindFlag : uint32_t
    {
    	None           = 0,			 // 无绑定标志
    	VertexBuffer   = 0x1 << 0,   // 顶点缓冲区
    	IndexBuffer    = 0x1 << 1,   // 索引缓冲区
    	ConstantBuffer = 0x1 << 2,   // 常量缓冲区
    	ShaderResource = 0x1 << 3,   // 着色器资源视图 (SRV)
    	UnorderedAccess= 0x1 << 4,   // 无序访问视图 (UAV)
    	RenderTarget   = 0x1 << 5,   // 渲染目标
    	DepthStencil   = 0x1 << 6,   // 深度模板
    	StreamOutput   = 0x1 << 7,   // 流输出
    };
    ENUM_CLASS_FLAGS(BufferBindFlag);

    /**
     * @brief
     */
    struct BufferDesc
    {
        uint64_t SizeInBytes = 0;
        uint32_t Stride = 0;
        BufferBindFlag BindFlags = BufferBindFlag::None;
    };

    class RHI_API RHIBuffer : public RHIResource
    {
    public:
        /**
         * @brief
         * @param InDesc
         * @param InMemoryType
         */
        RHIBuffer(const BufferDesc& InDesc, RHIMemoryHeapType InMemoryType)
            : RHIResource(RRT_Buffer)
            , SizeInBytes(InDesc.SizeInBytes)
            , Stride(InDesc.Stride)
            , MemoryType(InMemoryType)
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
        virtual RHIMemoryHeapType GetMemoryType() const { return MemoryType; }

    protected:
        uint64_t SizeInBytes;
        uint32_t Stride;
        RHIMemoryHeapType MemoryType;
    };

    // Type alias
    using RHIVertexBuffer = RHIBuffer;
    using RHIIndexBuffer = RHIBuffer;

    class RHI_API RHIDefaultBuffer : public RHIBuffer
    {
    public:
        /**
         * @brief
         * @param InDesc
         */
        RHIDefaultBuffer(const BufferDesc& InDesc) : RHIBuffer(InDesc, RHIMemoryHeapType::Default) {}
    };

    class RHI_API RHIUploadBuffer : public RHIBuffer
    {
    public:
        /**
         * @brief
         * @param InDesc
         */
        RHIUploadBuffer(const BufferDesc& InDesc) : RHIBuffer(InDesc, RHIMemoryHeapType::Upload) {}

        // CPU writes, submits it for GPU to read
        virtual void* MapWrite(uint64_t offset = 0, uint64_t size = 0) = 0;
        virtual void  UnmapWrite(uint64_t offset = 0, uint64_t size = 0) = 0;
    };

    class RHI_API RHIReadbackBuffer : public RHIBuffer
    {
    public:
        /**
         * @brief
         * @param InDesc
         */
        RHIReadbackBuffer(const BufferDesc& InDesc) : RHIBuffer(InDesc, RHIMemoryHeapType::Readback) {}

        // After the GPU writes, the CPU reads
        virtual const void* MapRead(uint64_t offset = 0, uint64_t size = 0) = 0;
        virtual void UnmapRead(uint64_t offset = 0, uint64_t size = 0) = 0;
    };

    /**
     * @brief What a texture will be used for over its whole lifetime.
     *
     * Stated by the caller at creation time because neither backend lets usage be added later:
     * Vulkan fixes VK_IMAGE_USAGE_* inside VkImageCreateInfo, D3D12 fixes D3D12_RESOURCE_FLAG_*
     * inside the resource description. Deriving it from InitialState would be a guess, and a wrong
     * guess fails at draw time on one backend only - which is exactly what this layer exists to
     * prevent.
     */
    enum class TextureUsage : uint32_t
    {
        None            = 0,
        ShaderResource  = 0x1,   // Read by a shader (sampled)
        RenderTarget    = 0x2,   // Color attachment
        DepthStencil    = 0x4,   // Depth and/or stencil attachment
        UnorderedAccess = 0x8,   // Read-write inside a shader
        CopySource      = 0x10,  // Source of a transfer
        CopyDest        = 0x20,  // Destination of a transfer
    };
    ENUM_CLASS_FLAGS(TextureUsage);

    /**
     * @brief Texture Description.
     *
     * Width/Height are required. Depth, MipLevels, ArrayLayers and SampleCount accept zero as
     * "one", matching GetTextureSizeInBytes.
     */
    struct TextureDesc
    {
        RHITextureFormat Format = RHITextureFormat::Unknown;
        uint32_t Width          = UINT_INITIAL_VALUE;
        uint32_t Height         = UINT_INITIAL_VALUE;
        uint32_t Depth          = UINT_INITIAL_VALUE;
        uint32_t MipLevels      = UINT_INITIAL_VALUE;
        uint32_t ArrayLayers    = UINT_INITIAL_VALUE;
        uint32_t SampleCount    = UINT_INITIAL_VALUE;
        uint32_t SampleQuality  = UINT_INITIAL_VALUE;
        uint32_t Flags          = UINT_INITIAL_VALUE;
        /**
         * @brief What the texture will be used for over its lifetime.
         *
         * Decides the resource flags / image usage bits at creation, which cannot be widened later.
         */
        TextureUsage Usage      = TextureUsage::None;
        /**
         * @brief The state the texture is created in and therefore holds before the first barrier.
         */
        RHIResourceState InitialState = RHIResourceState::Common;
    };

    /**
     * @brief How many mip levels a texture of this size can hold before it reaches 1x1.
     *
     * Shared by both backends so "MipLevels is too large" is decided by one rule, not two.
     */
    constexpr uint32_t GetMaxTextureMipLevels(uint32_t Width, uint32_t Height)
    {
        uint32_t levels = 1;
        uint32_t extent = Width > Height ? Width : Height;
        while (extent > 1)
        {
            extent >>= 1;
            ++levels;
        }
        return levels;
    }

    /**
     * @brief Calculate the tightly packed storage size of a texture and all its mip levels.
     * Zero-valued optional dimensions/counts are treated as one.
     */
    constexpr uint64_t GetTextureSizeInBytes(const TextureDesc& Desc)
    {
        // Get the bytes per pixel and bytes per block for the texture format
        const uint64_t bytesPerPixel = GetTextureFormatBytesPerPixel(Desc.Format);
        const uint64_t bytesPerBlock = GetTextureFormatBytesPerBlock(Desc.Format);
        if (Desc.Width == 0 || Desc.Height == 0 || (bytesPerPixel == 0 && bytesPerBlock == 0))
            return 0;

        const uint32_t mipLevels = Desc.MipLevels == 0 ? 1 : Desc.MipLevels;
        const uint32_t depth = Desc.Depth == 0 ? 1 : Desc.Depth;
        const uint32_t arrayLayers = Desc.ArrayLayers == 0 ? 1 : Desc.ArrayLayers;
        const uint32_t sampleCount = Desc.SampleCount == 0 ? 1 : Desc.SampleCount;
        const auto mipDimension = [](uint32_t dimension, uint32_t mip) constexpr
        {
            if (mip >= 32)
                return 1u;
            const uint32_t mipDimension = dimension >> mip;
            return mipDimension == 0 ? 1u : mipDimension;
        };
        uint64_t totalSize = 0;

        // Calculate the size of each mip level and accumulate
        for (uint32_t mip = 0; mip < mipLevels; ++mip)
        {
            const uint32_t width = mipDimension(Desc.Width, mip);
            const uint32_t height = mipDimension(Desc.Height, mip);
            const uint32_t mipDepth = mipDimension(depth, mip);
            const uint64_t blocksWide = bytesPerBlock == 0 ? width : width / 4 + (width % 4 != 0);
            const uint64_t blocksHigh = bytesPerBlock == 0 ? height : height / 4 + (height % 4 != 0);

            uint64_t mipSize = bytesPerBlock == 0 ? bytesPerPixel : bytesPerBlock;
            const uint64_t factors[] = { blocksWide, blocksHigh, mipDepth, arrayLayers, sampleCount };
            for (uint64_t factor : factors)
            {
                if (factor != 0 && mipSize > (std::numeric_limits<uint64_t>::max)() / factor)
                    return 0;
                mipSize *= factor;
            }

            if (totalSize > (std::numeric_limits<uint64_t>::max)() - mipSize)
                return 0;
            totalSize += mipSize;

            if (mip + 1 < mipLevels && width == 1 && height == 1 && mipDepth == 1)
                return 0;
        }

        return totalSize;
    }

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

    /**
     * @brief Image aspect exposed by an attachment view.
     *
     * Color applies to color formats, Depth to depth-only formats, and DepthStencil to
     * combined depth-stencil formats. D3D12 cannot isolate one plane of a combined format,
     * so there is no Stencil-only value.
     */
    enum class RHIImageAspect : uint8_t
    {
        Color,
        Depth,
        DepthStencil
    };

    class RHI_API RHIRenderTargetView : public RHIResource
    {
    public:
        /**
         * @brief A render target view always knows the extent and format of the area it addresses.
         *
         * The size is mandatory: a view created without it cannot validate a render area, cannot
         * check that MRT attachments agree, and cannot describe itself to the caller. Both
         * backends take it from the texture description they were created from.
         *
         * @param InWidth  Width of the viewed subresource, in pixels
         * @param InHeight Height of the viewed subresource, in pixels
         * @param InFormat Format exposed by the view
         * @param InAspect Aspect exposed by the view; render target views use Color
         * @param bInSwapChainBackBuffer True when the view wraps a swap chain back buffer
         */
        RHIRenderTargetView(uint32_t InWidth, uint32_t InHeight, RHITextureFormat InFormat,
            RHIImageAspect InAspect = RHIImageAspect::Color, bool bInSwapChainBackBuffer = false)
            : RHIResource(RRT_RenderTargetView), m_Width(InWidth), m_Height(InHeight)
            , m_Format(InFormat), m_Aspect(InAspect), m_bSwapChainBackBuffer(bInSwapChainBackBuffer) {}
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
         * @brief
         * @return Format exposed by this view
         */
        RHITextureFormat GetFormat() const { return m_Format; }
        /**
         * @brief
         * @return Image aspect exposed by this view
         */
        RHIImageAspect GetAspect() const { return m_Aspect; }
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
        RHITextureFormat m_Format;
        RHIImageAspect m_Aspect;
        bool m_bSwapChainBackBuffer;
    };

    class RHI_API RHIDepthStencilView : public RHIResource
    {
    public:
        /**
         * @brief A depth-stencil view always knows the extent and format of the area it addresses.
         *
         * Same rule as RHIRenderTargetView: the size is mandatory so that the backend can check
         * depth-stencil extent against the color attachments instead of silently rendering into
         * a mismatched region.
         *
         * @param InWidth  Width of the viewed subresource, in pixels
         * @param InHeight Height of the viewed subresource, in pixels
         * @param InFormat Format exposed by the view
         * @param InAspect Aspect exposed by the view (Depth for depth-only formats, DepthStencil for combined formats)
         */
        RHIDepthStencilView(uint32_t InWidth, uint32_t InHeight, RHITextureFormat InFormat,
            RHIImageAspect InAspect)
            : RHIResource(RRT_DepthStencilView), m_Width(InWidth), m_Height(InHeight)
            , m_Format(InFormat), m_Aspect(InAspect) {}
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
        /**
         * @brief
         * @return Format exposed by this view
         */
        RHITextureFormat GetFormat() const { return m_Format; }
        /**
         * @brief
         * @return Image aspect exposed by this view
         */
        RHIImageAspect GetAspect() const { return m_Aspect; }

    private:
        uint32_t m_Width;
        uint32_t m_Height;
        RHITextureFormat m_Format;
        RHIImageAspect m_Aspect;
    };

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
} // namespace RHI
