#pragma once

#include "RHI_API.h"

#include <cstdint>

namespace RHI
{
    /**
     * @brief An enumeration of the different RHI reference types.
     */
    enum RHIResourceType : uint8_t
    {
        RRT_None,

        RRT_SamplerState,
        RRT_RasterizerState,
        RRT_DepthStencilState,
        RRT_BlendState,
        RRT_VertexDeclaration,
        RRT_VertexShader,
        RRT_MeshShader,
        RRT_AmplificationShader,
        RRT_PixelShader,
        RRT_GeometryShader,
        RRT_RayTracingShader,
        RRT_ComputeShader,
        RRT_GraphicsPipelineState,
        RRT_ComputePipelineState,
        RRT_RayTracingPipelineState,
        RRT_BoundShaderState,
        RRT_UniformBufferLayout,
        RRT_UniformBuffer,
        RRT_Buffer,
        RRT_Texture,
        RRT_TextureReference,
        RRT_TimestampCalibrationQuery,
        RRT_GPUFence,
        RRT_RenderQuery,
        RRT_RenderQueryPool,
        RRT_Viewport,
        RRT_ConstantBufferView,
        RRT_UnorderedAccessView,
        RRT_ShaderResourceView,
        RRT_DepthStencilView,
        RRT_RenderTargetView,
        RRT_RayTracingAccelerationStructure,
        RRT_RayTracingShaderBindingTable,
        RRT_StagingBuffer,
        RRT_CustomPresent,
        RRT_ShaderLibrary,
        RRT_ShaderBundle,
        RRT_WorkGraphShader,
        RRT_WorkGraphPipelineState,
        RRT_StreamSourceSlot,
        RRT_ResourceCollection,

        RRT_Num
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
}
