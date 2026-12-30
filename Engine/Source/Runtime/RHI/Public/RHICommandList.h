#pragma once

#include "Common/RHI_API.h"
#include "RHIResource.h"
#include "Common/RHIDefinitions.h"
#include "RHIDescriptorHeap.h"
#include "RHIRootSignature.h" // RootSignatureDesc
#include "RHIPipelineState.h" // GraphicsPipelineStateDesc, ComputePipelineStateDesc

#include <vector>
#include <memory>
#include <atomic>
#include <cstdint>
#include <Utilities/EnumClassFlags.h>

namespace RHI
{
    /**
     * @brief Command Type.
     */
    enum class RHICmdType : uint8_t
    {
    	Graphics,
    	Compute,
    	Copy
    };

    /**
     * @brief Resource Barrier Type.
     */
    enum class ResourceBarrierType : uint8_t
    {
    	Transition,  // Transition Barrier
    	Aliasing,    // Aliasing Barrier
    	UAV          // UAVBarrier
    };

    /**
     * @brief Resource Type.
     */
    enum class BarrierResourceType : uint8_t
    {
    	Texture, // Texture
    	Buffer  // Buffer
    };

    /**
     * @brief Resource Barrier Flags.
     */
    enum class ResourceBarrierFlags : uint8_t
    {
    	None       = 0,
    	BeginOnly  = 0x1,  // Begin Only Barrier
    	EndOnly    = 0x2   // End Only Barrier
    };
    ENUM_CLASS_FLAGS(ResourceBarrierFlags);

    /**
     * @brief Resource Transition Barrier Description.
     */
    struct ResourceTransitionBarrier
    {
        class RHIResource*          pResource       = nullptr;     // Resource Pointer
        uint32_t                    Subresource     = UINT_INITIAL_VALUE;   // Subresource Index (-1 for all)
        RHIResourceState            StateBefore     = RHIResourceState::Common;   // State Before Transition
        RHIResourceState            StateAfter      = RHIResourceState::Common;    // State After Transition
    };

    /**
     * @brief Resource Aliasing Barrier Description.
     */
    struct ResourceAliasingBarrier
    {
        class RHIResource* pResourceBefore = nullptr;  // Resource Before Transition
        class RHIResource* pResourceAfter  = nullptr;   // Resource After Transition
    };

    /**
     * @brief UAV Barrier Description.
     */
    struct ResourceUAVBarrier
    {
        class RHIResource* pResource = nullptr;  // UAV Resource（can be nullptr）
    };

    /**
     * @brief Resource Barrier Description.
     */
    struct BarrierDesc
    {
        ResourceBarrierType   Type              = ResourceBarrierType::Transition;
        BarrierResourceType   ResourceType      = BarrierResourceType::Buffer;
        ResourceBarrierFlags  Flags             = ResourceBarrierFlags::None;
        union
        {
            ResourceTransitionBarrier Transition;
            ResourceAliasingBarrier   Aliasing;
            ResourceUAVBarrier        UAV;
        };
    };

    /**
     * @brief Render area of a rendering scope.
     *
     * Width or Height of zero means "the full extent of the attachments": Vulkan takes the size from
     * the first attachment, D3D12 passes a null rect, which also clears the whole resource.
     */
    struct RHIRenderArea
    {
        uint32_t X      = UINT_INITIAL_VALUE;   // Offset X
        uint32_t Y      = UINT_INITIAL_VALUE;   // Offset Y
        uint32_t Width  = UINT_INITIAL_VALUE;   // 0 = full attachment width
        uint32_t Height = UINT_INITIAL_VALUE;   // 0 = full attachment height
    };

    /**
     * @brief
     */
    enum class RHIClearFlags : uint8_t
    {
        None = 0,
        Depth = 1 << 0,      			// 0b0001 (1)
        Stencil = 1 << 1,    			// 0b0010 (2)
        DepthStencil = Depth | Stencil  // 0b0011 (3)
    };
    ENUM_CLASS_FLAGS(RHIClearFlags);

    /**
     * @brief How an attachment is treated when a rendering scope begins.
     *
     * Vulkan maps these straight to VkAttachmentLoadOp. D3D12 has no render-pass concept, so the
     * backend translates them into commands: Load emits nothing, Clear emits ClearRenderTargetView /
     * ClearDepthStencilView. DontCare is an explicit permission to keep the previous contents on
     * D3D12 (which cannot express "discard") and is a real discard hint on Vulkan.
     */
    enum class RHILoadOp : uint8_t
    {
        Load = 0,       // Preserve the previous contents
        Clear = 1,      // Clear to the value carried by the attachment description
        DontCare = 2    // Contents are undefined; the backend may skip loading them
    };

    /**
     * @brief How an attachment is treated when a rendering scope ends.
     */
    enum class RHIStoreOp : uint8_t
    {
        Store = 0,      // Keep the rendered contents
        DontCare = 1    // Contents may be discarded after the scope
    };

    /**
     * @brief One color attachment of a rendering scope.
     */
    struct RHIRenderAttachmentDesc
    {
        class RHIRenderTargetView* pView = nullptr;                     // Attachment view
        RHILoadOp  LoadOp  = RHILoadOp::Load;                           // Load / Clear / DontCare
        RHIStoreOp StoreOp = RHIStoreOp::Store;                         // Store / DontCare
        float ClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };               // Used when LoadOp is Clear
    };

    /**
     * @brief Depth-stencil attachment of a rendering scope.
     *
     * A null pView means the scope has no depth-stencil attachment; in that case every other field
     * must keep its default, otherwise the description contradicts itself.
     */
    struct RHIDepthStencilAttachmentDesc
    {
        class RHIDepthStencilView* pView = nullptr;                     // Attachment view (nullptr = none)
        RHILoadOp  DepthLoadOp      = RHILoadOp::Load;                  // Depth load operation
        RHIStoreOp DepthStoreOp     = RHIStoreOp::Store;                // Depth store operation
        RHILoadOp  StencilLoadOp    = RHILoadOp::Load;                  // Stencil load operation
        RHIStoreOp StencilStoreOp   = RHIStoreOp::Store;                // Stencil store operation
        float   ClearDepth          = 1.0f;                             // Used when DepthLoadOp is Clear
        uint8_t ClearStencil        = 0;                                // Used when StencilLoadOp is Clear
        // Whether the depth format really carries a stencil aspect. This cannot be derived from the
        // view, and both backends need it: Vulkan must not hand over a stencil attachment for a
        // depth-only format, and D3D12 must not set D3D12_CLEAR_FLAG_STENCIL on it.
        bool HasStencil             = false;
    };

    /**
     * @brief Explicit rendering scope description.
     *
     * This is the contract that replaces the implicit "OMSetRenderTargets starts a render pass"
     * behaviour on Vulkan: the scope is opened and closed by the caller, so load/store operations,
     * clear values and the render area are stated once instead of being inferred.
     */
    struct RHIRenderingDesc
    {
        uint32_t NumColorAttachments = UINT_INITIAL_VALUE;                                  // 0..MAX_RENDER_TARGETS
        RHIRenderAttachmentDesc ColorAttachments[MAX_RENDER_TARGETS] = {};                   // Color attachments
        RHIDepthStencilAttachmentDesc DepthStencil{};                                        // Optional depth-stencil
        RHIRenderArea RenderArea{};                                                          // 0 size = full extent
    };

    /**
     * @brief
     */
    enum class RHIPrimitiveTopology : uint8_t
    {
    	Undefined,
    	PointList,
    	LineList,
    	LineStrip,
    	TriangleList,
    	TriangleStrip,
    	LineListAdj,
    	LineStripAdj,
    	TriangleListAdj,
    	TriangleStripAdj,
    	ControlPointPatchList
    };

    /**
     * @brief
     */
    enum class RHIIndexFormat : uint8_t
    {
    	Uint16,
    	Uint32
    };

    /**
     * @brief
     */
    struct RHIRect
    {
    	float left;
    	float top;
    	float right;
    	float bottom;
    };

    /**
     * @brief
     */
    struct RHIViewport
    {
    	float topLeftX;
    	float topLeftY;
    	float width;
    	float height;
    	float minDepth;
    	float maxDepth;
    };

    class RHI_API RHICommandPool 
    {
        public:
            /**
             * @brief
             * @param InType
             */
            RHICommandPool (RHICmdType InType);
            /**
             * @brief
             */
            virtual ~RHICommandPool();

            /**
             * @brief
             * @return
             */
            RHICmdType GetCmdType() const { return CmdType; }
            /**
             * @brief reset command pool memory
             */
            virtual void Reset() const = 0;
            /**
             * @brief get is recording
             * @return
             */
            bool IsRecording() const { return m_IsRecording.load(std::memory_order_relaxed); }
            /**
             * @brief set is recording
             * @param isRecording
             */
            void SetIsRecording(bool isRecording) { m_IsRecording.store(isRecording, std::memory_order_relaxed); }
        private:
            RHICmdType CmdType;
            // This is mainly to prevent users from recording with multiple threads.
            std::atomic<bool> m_IsRecording = false;
    };

    // By default, we use non-constant pointers, but that doesn't mean the actual subclass being pointed to is constant.
    using RHICommandPoolPtr = RHICommandPool*;

    /**
     * @brief Describes a copy between a buffer and a texture.
     *
     * A zero Width / Height / Depth selects the full extent of the corresponding mip level.
     * X / Y / Z are offsets within the texture.
     * BufferOffset, RowPitch, and SlicePitch are expressed in bytes.
     */
    struct RHITextureCopyDesc
    {
        uint32_t MipLevel = 0;
        uint32_t BaseArrayLayer = 0;
        uint32_t LayerCount = 1;

        uint32_t X = 0;
        uint32_t Y = 0;
        uint32_t Z = 0;
        uint32_t Width = 0;
        uint32_t Height = 0;
        uint32_t Depth = 0;

        uint64_t BufferOffset = 0;
        uint32_t RowPitch = 0;
        uint32_t SlicePitch = 0;
    };

    class RHI_API RHICommandList
    {
    public:
        /**
         * @brief
         * @param pCommandPool
         */
        RHICommandList(RHICommandPoolPtr pCommandPool);
        /**
         * @brief
         */
        virtual ~RHICommandList();

        /**
         * @brief
         */
        virtual void BeginRecording() = 0;
        /**
         * @brief
         */
        virtual void EndRecording() = 0;

        // Input assembler
        /**
         * @brief
         * @param topology
         * @param controlPointCount
         */
        virtual void IASetPrimitiveTopology(RHIPrimitiveTopology topology, uint32_t controlPointCount = 1) = 0;
        /**
         * @brief
         * @param startSlot
         * @param numBuffers
         * @param ppBuffers
         * @param pOffsets
         */
        virtual void IASetVertexBuffers(uint32_t startSlot, uint32_t numBuffers, RHIBuffer* const* ppBuffers, const uint64_t* pOffsets = nullptr) = 0;
        /**
         * @brief Binds the index buffer every subsequent DrawIndexed resolves its indices from.
         *
         * The binding is sticky for the command list, like the vertex buffers.
         *
         * @param pIndexBuffer Must not be null. There is no unbind: Vulkan cannot express it, so the
         *                     RHI does not offer it and both backends throw on a null buffer.
         * @param format       Width of one index; it also fixes what a legal offset is.
         * @param offset       Byte offset of the first index inside the buffer. Must be a multiple of
         *                     the index size (2 for Uint16, 4 for Uint32) and inside the buffer.
         */
        virtual void IASetIndexBuffer(RHIBuffer* pIndexBuffer, RHIIndexFormat format, uint64_t offset = 0) = 0;

        // Rasterizer
        /**
         * @brief
         * @param numViewports
         * @param pViewports
         */
        virtual void RSSetViewports(uint32_t numViewports, const RHIViewport* pViewports) = 0;
        /**
         * @brief
         * @param numRects
         * @param pRects
         */
        virtual void RSSetScissorRects(uint32_t numRects, const RHIRect* pRects) = 0;
        
        // Output merger state
        /**
        * @brief Open an explicit rendering scope and bind its attachments.
        *
        * Load/store ops, clear values and render area are declared once here.
        * @param desc Rendering scope description
        */
        virtual void BeginRendering(const RHIRenderingDesc& desc) = 0;

        /**
        * @brief Close the scope opened by BeginRendering.
        */
        virtual void EndRendering() = 0;
        
        // Draw
        /**
         * @brief
         * @param vertexCount
         * @param startVertexLocation
         */
        virtual void Draw(uint32_t vertexCount, uint32_t startVertexLocation) = 0;
        /**
         * @brief
         * @param indexCount
         * @param startIndexLocation
         * @param baseVertexLocation
         */
        virtual void DrawIndexed(uint32_t indexCount, uint32_t startIndexLocation, int32_t baseVertexLocation) = 0;
        /**
         * @brief
         * @param vertexCountPerInstance
         * @param instanceCount
         * @param startVertexLocation
         * @param startInstanceLocation
         */
        virtual void DrawInstanced(uint32_t vertexCountPerInstance, uint32_t instanceCount, uint32_t startVertexLocation, uint32_t startInstanceLocation) = 0;
        /**
         * @brief
         * @param indexCountPerInstance
         * @param instanceCount
         * @param startIndexLocation
         * @param baseVertexLocation
         * @param startInstanceLocation
         */
        virtual void DrawIndexedInstanced(uint32_t indexCountPerInstance, uint32_t instanceCount, uint32_t startIndexLocation, int32_t baseVertexLocation, uint32_t startInstanceLocation) = 0;
        /**
         * @brief
         * @param threadGroupCountX
         * @param threadGroupCountY
         * @param threadGroupCountZ
         */
        virtual void Dispatch(uint32_t threadGroupCountX, uint32_t threadGroupCountY, uint32_t threadGroupCountZ) = 0;

        // Clear
        /**
         * @brief Clears one color attachment of the scope that is currently open.
         *
         * The view must be one of the attachments declared by the open BeginRendering call, and the
         * clear covers that scope's render area. Both are enforced by the backends: a view that is
         * not bound to the scope throws, and clearing outside a scope throws.
         *
         * @param pView      Color attachment view, already bound by the open scope
         * @param colorRGBA  RGBA clear color
         */
        virtual void ClearRenderTargetView(class RHIRenderTargetView* pView, const float* colorRGBA) = 0;
        /**
         * @brief Clears the depth-stencil attachment of the scope that is currently open.
         *
         * Same scope rule as ClearRenderTargetView: the view must be the depth-stencil attachment of
         * the open BeginRendering call, and the clear covers that scope's render area.
         *
         * clearFlags is restricted to what both backends can honour:
         * - no stencil aspect in the scope (RHIRenderingDesc.DepthStencil.HasStencil == false):
         *   Depth only;
         * - combined depth-stencil attachment: DepthStencil only, because Vulkan clears both aspects
         *   in a single attachment clear and cannot touch one of them alone.
         *
         * @param pView       Depth-stencil attachment view, already bound by the open scope
         * @param clearFlags  Which aspects to clear
         * @param depth       Depth value to write when Depth is set
         * @param stencil     Stencil value to write when Stencil is set
         */
        virtual void ClearDepthStencilView(class RHIDepthStencilView* pView, RHIClearFlags clearFlags, float depth, uint8_t stencil) = 0;

        // Resource operation
        /**
         * @brief Copies an entire buffer.
         *
         * The source and destination buffers must have the same size, and the heap type
         * direction must be valid. The caller is responsible for transitioning resource states
         * before recording the copy.
         */
        virtual void CopyBufferToBuffer(RHIBuffer* pDstBuffer, RHIBuffer* pSrcBuffer) = 0;
        /**
         * @brief Copies a buffer into a texture.
         *
         * The destination texture must have TextureUsage::CopyDest. desc describes the layout
         * between the source buffer and the destination texture.
         */
        virtual void CopyBufferToTexture(RHITexture* pDstTexture, RHIBuffer* pSrcBuffer, const RHITextureCopyDesc& desc) = 0;
        /**
         * @brief Copies a texture into a buffer.
         *
         * The source texture must have TextureUsage::CopySource. desc describes the layout
         * between the source texture and the destination buffer.
         */
        virtual void CopyTextureToBuffer(RHIBuffer* pDstBuffer, RHITexture* pSrcTexture, const RHITextureCopyDesc& desc) = 0;
        /**
         * @brief Copies an entire texture.
         *
         * The source and destination textures must have the same format, dimensions, mip count,
         * array layer count, and sample count. The source texture must have
         * TextureUsage::CopySource, and the destination texture must have TextureUsage::CopyDest.
         */
        virtual void CopyTextureToTexture(RHITexture* pDstTexture, RHITexture* pSrcTexture) = 0;
        /**
         * @brief Copies a buffer region.
         *
         * Copies [srcOffset, srcOffset + numBytes) from the source buffer to
         * [dstOffset, dstOffset + numBytes) in the destination buffer. Buffers only, and the
         * heap type direction must be valid.
         */
        virtual void CopyBufferRegion(RHIBuffer* pDstBuffer, uint64_t dstOffset, RHIBuffer* pSrcBuffer, uint64_t srcOffset, uint64_t numBytes) = 0;

        // Resource barrier
        /**
         * @brief
         * @param numBarriers
         * @param pBarriers
         */
        virtual void ResourceBarrier(uint32_t numBarriers, const BarrierDesc* pBarriers) = 0;

        // Root signature set
        /**
         * @brief
         * @param pRootSignature
         */
        virtual void SetGraphicsRootSignature(RHIRootSignature* pRootSignature) = 0;
        /**
         * @brief
         * @param pRootSignature
         */
        virtual void SetComputeRootSignature(RHIRootSignature* pRootSignature) = 0;

        // Descriptor heap set
        /**
         * @brief Binds the descriptor heap used by this command list.
         * @param pDescriptorHeap The RHI descriptor heap to bind.
         */
        virtual void SetDescriptorHeap(RHIDescriptorHeap* pDescriptorHeap) = 0;

        // Pipeline state set
        /**
         * @brief Bind a pipeline state.
         *
         * Graphics PSOs must be bound inside an open rendering scope (between BeginRendering and
         * EndRendering); binding one outside throws so its attachment formats can be checked against
         * the active targets. Compute PSOs are not subject to the rendering scope restriction.
         *
         * @param pPipelineState
         * @param stateType
         */
        virtual void SetPipelineState(RHIPipelineState* pPipelineState, PipelineStateType stateType) = 0;

        // Graphics pipeline binding
        /**
         * @brief Binds a descriptor table root parameter.
         * @param rootParameterIndex Root parameter index.
         * @param firstDescriptorIndex First descriptor index within the table's quota type.
         */
        virtual void SetGraphicsRootDescriptorTable(uint32_t rootParameterIndex, uint32_t firstDescriptorIndex) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param gpuVirtualAddress
         */
        virtual void SetGraphicsRootConstantBufferView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param gpuVirtualAddress
         */
        virtual void SetGraphicsRootShaderResourceView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param gpuVirtualAddress
         */
        virtual void SetGraphicsRootUnorderedAccessView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) = 0;
        /**
         * @brief The last parameter is to set the offset of your data in the target buffer
         * @param rootParameterIndex
         * @param value
         * @param destOffsetIn32BitValues
         */
        virtual void SetGraphicsRoot32BitConstant(uint32_t rootParameterIndex, uint32_t value, uint32_t destOffsetIn32BitValues) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param num32BitValues
         * @param pSrcData
         * @param destOffsetIn32BitValues
         */
        virtual void SetGraphicsRoot32BitConstants(uint32_t rootParameterIndex, uint32_t num32BitValues, const void* pSrcData, uint32_t destOffsetIn32BitValues) = 0;

        // Compute pipeline binding
        /**
         * @brief Binds a descriptor table root parameter.
         * @param rootParameterIndex Root parameter index.
         * @param firstDescriptorIndex First descriptor index within the table's quota type.
         */
        virtual void SetComputeRootDescriptorTable(uint32_t rootParameterIndex, uint32_t firstDescriptorIndex) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param gpuVirtualAddress
         */
        virtual void SetComputeRootConstantBufferView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param gpuVirtualAddress
         */
        virtual void SetComputeRootShaderResourceView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param gpuVirtualAddress
         */
        virtual void SetComputeRootUnorderedAccessView(uint32_t rootParameterIndex, uint64_t gpuVirtualAddress) = 0;
        /**
         * @brief The last parameter is to set the offset of your data in the target buffer
         * @param rootParameterIndex
         * @param value
         * @param destOffsetIn32BitValues
         */
        virtual void SetComputeRoot32BitConstant(uint32_t rootParameterIndex, uint32_t value, uint32_t destOffsetIn32BitValues) = 0;
        /**
         * @brief
         * @param rootParameterIndex
         * @param num32BitValues
         * @param pSrcData
         * @param destOffsetIn32BitValues
         */
        virtual void SetComputeRoot32BitConstants(uint32_t rootParameterIndex, uint32_t num32BitValues, const void* pSrcData, uint32_t destOffsetIn32BitValues) = 0;

    protected:
        // Command pool pointer
        RHICommandPoolPtr m_pCommandPool;
    };

    // Basic queue
    class RHI_API RHICommandQueue
    {
    public:
        /**
         * @brief
         * @param InType
         */
        RHICommandQueue(RHICmdType InType);
        /**
         * @brief
         */
        virtual ~RHICommandQueue();

        /**
         * @brief
         * @return
         */
        RHICmdType GetQueueType() const { return QueueType; }

        /**
         * @brief All queues must be able to execute commands
         * @param cmdLists
         */
        virtual void ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists) = 0;
        /**
         * @brief All queues must be able to block-wait (for exit or resource synchronization)
         */
        virtual void WaitForGPU() = 0;
        /**
         * @brief All queues can query timestamps (for performance analysis)
         * @param frequency
         * @return
         */
        virtual bool GetTimestampFrequency(uint64_t* frequency) = 0;

    protected:
        RHICmdType QueueType;
    };

    // Frame queue
    class RHI_API RHIFrameCommandQueue : public RHICommandQueue
    {
    public:
        /**
         * @brief
         * @param InType
         */
        RHIFrameCommandQueue(RHICmdType InType);
        /**
         * @brief
         */
        virtual ~RHIFrameCommandQueue();

        /**
         * @brief
         */
        virtual void BeginFrame() = 0;
        /**
         * @brief
         */
        virtual void EndFrame() = 0;
        /**
         * @brief
         */
        virtual void Present() = 0;
        /**
         * @brief
         * @param Info
         */
        virtual void SetGraphicsQueueRequirements(GraphicsQueueRequirements* Info) = 0;
        /**
         * @brief
         * @param cmdPool
         */
        virtual void ResetCommandPoolMemory(const RHICommandPool* cmdPool) = 0;
        /**
         * @brief
         * @return
         */
        virtual uint64_t GetFrameIndex() const = 0;

        /**
         * @brief Whether a frame is currently open, i.e. between BeginFrame and EndFrame.
         * Graphics frame queues reject command submission outside an active frame.
         */
        [[nodiscard]] bool IsFrameActive() const { return m_FrameActive; }

    protected:
        // Maintained by the backend BeginFrame/EndFrame implementations. Only the graphics frame
        // queue derives from this class, so compute/copy queues are intentionally unaffected.
        bool m_FrameActive = false;
    };
} // namespace RHI
