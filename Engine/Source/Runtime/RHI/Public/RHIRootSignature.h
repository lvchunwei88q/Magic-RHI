#pragma once

#include "Common/RHI_API.h"
#include <cstdint>
#include <Utilities/EnumClassFlags.h>
#include <vector>

namespace RHI
{
    class Device; // forward declaration

    /**
     * @brief 根参数类型。
     * 根签名描述 Shader 的资源布局，包括描述符表、常量缓冲区、CBV、SRV、UAV 等。
     */
    enum class RootParameterType : uint8_t
    {
    	DescriptorTable,
    	Constants,
    	CBV,
    	SRV,
    	UAV
    };

    /**
     * @brief 描述符表类型。采样器只能在描述符表中使用。
     */
    enum class DescriptorRangeType : uint32_t
    {
        SRV     = 0,  // 着色器资源视图（纹理、结构化缓冲区等） - 只读
        UAV     = 1,  // 无序访问视图 - 可读写
        CBV     = 2,  // 常量缓冲区视图
        Sampler = 3,  // 采样器（纹理采样状态）
    };

    /**
     * @brief
     */
    enum class RootSignatureFlags : uint32_t
    {
    	None = 0, // None - default

    	// ===== Pipeline state control =====
    	AllowInputAssemblerInputLayout = 0x1,
    	AllowStreamOutput = 0x2,

    	// ===== Stage access control =====
        DenyVertexShaderRootAccess       = 0x4,    // Prohibit VS 
        DenyHullShaderRootAccess         = 0x8,    // Prohibit HS
        DenyDomainShaderRootAccess       = 0x10,   // Prohibit DS
        DenyGeometryShaderRootAccess     = 0x20,   // Prohibit GS
        DenyPixelShaderRootAccess        = 0x40,   // Prohibit PS
        DenyComputeShaderRootAccess      = 0x200,  // Prohibit CS

    	// ===== Mesh Shading pipeline =====
    	AllowAmplificationShaderRootAccess  = 0x80, // Allow AM（放大着色器）
    	AllowMeshShaderRootAccess        	= 0x100, // Allow MS（网格着色器）
    };
    ENUM_CLASS_FLAGS(RootSignatureFlags);

    /**
     * @brief
     */
    enum class ShaderVisibility : uint8_t
    {
        None = 0, 	           // None
        All = 1, 	           // Visible in all stages
        Vertex = 2,            // Vertex shader only
        Hull = 3,              // Hull shader only
        Domain = 4,            // Domain shader only
        Geometry = 5,          // Geometry shader only
        Pixel = 6,             // Pixel shader only
        Amplification = 7,     // Amplification shader only
        Mesh = 8,              // Mesh shader only
        Compute = 9,           // Compute shader only
    };

    /**
     * @brief RootSignature layout, descriptor heap data, and binding relationship overview.
    RootSignature ( Layout Definition)
    ┌─────────────────────────────────────────┐
    │ arg0: CBV (b0)                          │  ← 说："参数0是一个常量缓冲区"
    │ arg1: DescriptorTable (t0-t4)           │  ← 说："参数1是5个纹理"
    │ arg2: Constants (根常量)                 │  ← 说："参数2是4个32位常量"
    └─────────────────────────────────────────┘

    DescriptorHeap (Actual Data)
    ┌─────────────────────────────────────────┐
    │ slot0: texture0 descriptor              │
    │ slot1: texture1 descriptor              │
    │ slot2: texture2 descriptor              │
    └─────────────────────────────────────────┘

    渲染时的绑定：
    SetGraphicsRootSignature(根签名)  →  告诉GPU用这个布局
    SetGraphicsRootDescriptorTable(1, 描述符堆的GPU地址)  →  告诉GPU数据在哪

    并且在PSO创建之前可以设置RootSignature 与 Descriptor，
    在创建PSO之后RootSignature不允许在进行改变，但是Descriptor可以改变。
     */

    /**
     * @brief
     */
    struct DescriptorRangeDesc
    {
        /**
         * @brief
        记住RootParameterDesc所有的这一切没有任何的实际的资源，他们所作的仅仅只是设置了资源布局
        ShaderRegister 是唯一一个可以确定描述符表中的元素所指向的资源在Shader中的寄存器位置，
        比如ShaderRegister  = 0 那么对应Shader的资源开始寄存器就是b0，ShaderRegister   = 1 则为b1.

        如果Range0 有三个CBV资源，那么则从b0（举例）开始直到b2为止，如果Range1也是CBV类型，
        那么我们需要更新ShaderRegister 为 3 否则将会导致同一个寄存器有两个不同的值，但是如果是不同资源则不需要设置，
        因为类型不同则寄存器空间不同，不冲突,并且描述符表中的所有Range都必须来自同一个堆中。

        并且只有描述符表才需要使用描述符堆，根量缓冲区和根常量不需要。

        OffsetInDescriptorsFromTableStart代表了资源描述符列表的索引偏移，默认来说我们使用叠加的方式，
        比如Range0 有三个CBV资源 那么Range1就应该在3开始设置自己的指向，
        如果我们把Range1设置为0那么Range1就会将Range0 设置的指向覆盖，这样可以将不同的寄存器指向同一资源。

        但是一般来说我们不推荐你去更改OffsetInDescriptorsFromTableStart，
        但是ShaderRegister 在多个元素时基本上是必需要设置的。
         */
        DescriptorRangeType RangeType = DescriptorRangeType::CBV;
        uint32_t NumDescriptors = 1u;                   // Number of descriptors in the range
        uint32_t ShaderRegister = 0u;                   // Shader register start index
        uint32_t RegisterSpace = 0u;                    // Register space (space0 , space1 , space2 , ...)  
        uint32_t OffsetInDescriptorsFromTableStart = ~0u;     // Offset -> Append
    };

    /**
     * @brief
     */
    struct RootParameterDesc
    {
        RootParameterType Type;                             // Root parameter type
        ShaderVisibility Visibility = ShaderVisibility::All;// Visibility

        union
        {
            // ===== Descriptor Table =====
            struct
            {
                uint32_t NumDescriptorRanges;
                const DescriptorRangeDesc* pDescriptorRanges;
            } DescriptorTable;

            // ===== Root Descriptor =====
            struct
            {
                uint32_t ShaderRegister;// Shader register start index
                uint32_t RegisterSpace; // Register space (space0 , space1 , space2 , ...)
            } Descriptor;

            // ===== Root Constants =====
            struct
            {
                uint32_t ShaderRegister;// Shader register start index
                uint32_t RegisterSpace; // Register space (space0 , space1 , space2 , ...)
                uint32_t Num32BitValues;
            } Constants;
        };
    };

    /**
     * @brief
     */
    struct RootSignatureDesc
    {
        // A root signature can have multiple slots, and each RootParameterDesc is like a 'slot' in the root signature.
        std::vector<RootParameterDesc> Parameters;
        RootSignatureFlags Flags = RootSignatureFlags::None;
    };

    class RHI_API RHIRootSignature
    {
    public:
        /**
         * @brief
         */
        RHIRootSignature();
        /**
         * @brief
         */
        virtual ~RHIRootSignature();

        /**
         * @brief
         * @param device
         * @param desc
         * @return
         */
        virtual bool Initialize(Device* device, const RootSignatureDesc& desc) = 0;
        /**
         * @brief
         */
        virtual void Shutdown() = 0;

        /**
         * @brief
         * @return
         */
        virtual bool IsValid() const = 0;
    };
}
