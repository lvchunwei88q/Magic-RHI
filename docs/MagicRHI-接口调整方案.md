# Magic-RHI 接口调整方案

> 面向对象：公共 RHI 接口及 D3D12、Vulkan 实现。
> 当前代码基线：HEAD `f862722`，`VERSION` 0.6.5.22，本轮复核日期 2026-12-05。
> 本文只描述接口方向和实施顺序，具体缺陷以 [问题清单](MagicRHI-问题清单.md) 为准。本文中的“拟调整”不代表已经实现；**已经落地并验证的部分集中于第 5.4 节和第 11 节**。
> 本轮已执行全量 Debug 构建，并实跑 `TestHelloTriangle`（D3D12 + Vulkan）、`TestSwapChain`、`TestBufferCopy`、`TestShaderCompile`，全部通过。

---

## 0. 核心结论

Magic-RHI 的目标不是照搬 D3D12，也不是把 Vulkan 的 `set / binding / layout / stage / access` 全部暴露给上层，而是建立一套**位于 D3D12 与 Vulkan 之间的公共语义**。

当前公共接口确实带有明显的 D3D12 形状，但这本身不是问题。后端分工可以是：

- D3D12：对公共接口做较直接的转发和字段转换；
- Vulkan：把公共语义翻译成 Dynamic Rendering、Descriptor Set、Push Constant 和 Pipeline Barrier。

真正需要调整的不是所有 D3D12 风格名称，而是少数**双后端语义不一致或无法低成本实现**的接口：

1. `OMSetRenderTargets` 在 D3D12 中只设置状态，在 Vulkan 中却隐式开始 Rendering（**已解决：该接口已从公共层删除**）；
2. Root CBV/SRV/UAV 直接接收 GPU Virtual Address，Vulkan 没有原生等价物；
3. `DescriptorHeap + Table Offset` 的绑定方式接近 D3D12，Vulkan 需要额外构造和缓存 Descriptor Set；
4. 纹理和采样器 View 创建参数不足，后端只能分配空槽位；
5. 动态状态契约没有区分 D3D12 的 PSO 静态状态与真正可动态修改的状态；
6. 固定功能状态用「状态对象指针」表达，而两个后端都只接受**值**（`D3D12_*_DESC` / `VkPipeline*CreateInfo`），这层对象在任何后端都没有对应物。

因此本轮原则是：**保留公共骨架，集中修正高摩擦接口，不做整套推倒重写。**

> 第 6 条是本轮新增并已落地：`RHIRasterizerState / RHIBlendState / RHIDepthStencilState` 三个空类已删除，改为 `RHIDefinitions.h` 中的值类型描述，详见 5.4。

---

## 1. 什么保留，什么调整

### 1.1 直接保留的公共骨架

以下抽象能够同时覆盖 D3D12 和 Vulkan，本轮不改变其总体形态：

- `Device / SwapChain / CommandPool / CommandList / CommandQueue`；
- Graphics、Compute、Copy 队列分类；
- `RHIBuffer / RHITexture / RHISamplerState` 及各类 View；
- Default、Upload、Readback 资源 Heap 分类；
- Graphics/Compute PSO 和 Shader 描述；
- Vertex/Index Buffer、Viewport、Scissor、Draw、Dispatch；
- `RootSignatureDesc` 作为后端无关的资源布局描述；
- 基于 `RHIResourceState` 的资源状态转换；
- 后端 DLL 动态加载和四个 C 导出函数。

`RootSignature`、`OM`、`IA` 等名称虽然源自 D3D 体系，但**名称相似不等于语义不能中立**。本轮不为改名而改名。

### 1.2 当前最明显的语义落差

| 公共接口 | D3D12 当前实现 | Vulkan 当前实现 | 判断 |
|---|---|---|---|
| `OMSetRenderTargets` | 直接设置 RTV/DSV | 隐式调用 `vkCmdBeginRenderingKHR` | **已解决**：接口删除，统一走 `BeginRendering` / `EndRendering` |
| `SetDescriptorHeaps` | 原生 `ID3D12GraphicsCommandList::SetDescriptorHeaps` | 空实现 | 属于后端细节，不应成为通用状态假设 |
| `Set*RootDescriptorTable` | Heap + Offset 转 GPU Handle | 需要生成并绑定 Descriptor Set | 先修 Vulkan，暂不急着重写公共接口 |
| `Set*RootConstantBufferView` 等 | 直接接收 GPU Virtual Address | 六个入口仍待实现 | 需要统一 Buffer + Offset 语义或明确后端模拟 |
| `ResourceBarrier` | 状态直接映射 | 状态继续展开为 Layout、Stage、Access | 属于合理的中间层设计，保留 |
| `Create*DescriptorView` | Buffer 路径较完整，Texture 路径信息不足 | 多个 Texture/Sampler 入口只分配槽位 | 必须补 View 描述 |

### 1.3 公共接口准入标准

新增公共接口或字段必须同时满足：

1. **表达的是两个后端都需要的语义**，而不是某个 API 的实现细节；
2. **无法从现有描述稳定推导**，或者现有推导会造成双后端行为不同；
3. **能消除一个明确的正确性、生命周期或表达能力问题**；
4. 公共头中不出现 `Vk*`、`D3D12_*`、原生句柄或原生布局类型；
5. **字段必须能被两个后端真正兑现**。只有一个后端能生效的字段（例如 D3D11 遗留的 `ScissorEnable`、D3D12 不存在的 `LineWidth`、需要 Vulkan 扩展的线抗锯齿开关）不得进入公共描述——它们会让调用方写出“看起来生效、实际被静默丢弃”的配置。

第 5 条是本轮新增的硬性约束，起因是第一版 `RasterizerStateDesc` 按 D3D11/D3D12 混合模型写了 12 个字段，其中 5 个只有单侧有效。

后端专有信息继续放在各自的 `Internal` 中。`GraphicsQueueRequirements` 这类中性基类若继续用于多态交接，必须先保证基类具有虚析构。

---

## 2. 第一优先级：显式 Rendering 范围

### 2.1 问题不在名称，而在隐藏行为

本轮之前，Vulkan 把 `OMSetRenderTargets` 当成 `BeginRendering`，并在 ResourceBarrier 或 EndRecording 时隐式结束。这会造成：

- 同一个公共函数在两端代表不同的生命周期；
- Barrier 是否允许出现在附件设置之后不明确；
- Clear、Draw、动态状态是否位于 Rendering 内不明确；
- 连续 Rendering 的附件和 RenderArea 缓存容易残留；
- D3D12 调用方很难从接口看出 Vulkan 的真实限制。

目标不是把 Vulkan 的 RenderPass 原样搬到公共层，而是给两端建立一个共同的、最小的 Rendering Scope。

### 2.2 建议接口（已按此形状落地，实际命名见下）

推荐使用 `BeginRendering / EndRendering`，而不是强调传统 RenderPass 对象。实际落地版本（2026-12-06，`RHIDefinitions.h` / `RHITypes.h` / `RHICommandList.h`）：

```cpp
enum class RHILoadOp : uint8_t { Load = 0, Clear = 1, DontCare = 2 };
enum class RHIStoreOp : uint8_t { Store = 0, DontCare = 1 };

struct RHIRenderArea
{
    uint32_t X = 0, Y = 0;
    uint32_t Width = 0, Height = 0;   // 0 = 取附件全尺寸
};

struct RHIRenderAttachmentDesc
{
    RHIRenderTargetView* pView = nullptr;
    RHILoadOp  LoadOp  = RHILoadOp::Load;
    RHIStoreOp StoreOp = RHIStoreOp::Store;
    float ClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
};

struct RHIDepthStencilAttachmentDesc
{
    RHIDepthStencilView* pView = nullptr;      // nullptr = 本 scope 无深度附件
    RHILoadOp  DepthLoadOp    = RHILoadOp::Load;
    RHIStoreOp DepthStoreOp   = RHIStoreOp::Store;
    RHILoadOp  StencilLoadOp  = RHILoadOp::Load;
    RHIStoreOp StencilStoreOp = RHIStoreOp::Store;
    float   ClearDepth   = 1.0f;
    uint8_t ClearStencil = 0;
    bool    HasStencil   = false;              // 格式是否真含模板分量
};

struct RHIRenderingDesc
{
    uint32_t NumColorAttachments = 0;
    RHIRenderAttachmentDesc ColorAttachments[MAX_RENDER_TARGETS] = {};
    RHIDepthStencilAttachmentDesc DepthStencil{};
    RHIRenderArea RenderArea{};
};

virtual void BeginRendering(const RHIRenderingDesc& desc) = 0;
virtual void EndRendering() = 0;
```

两处比初版方案多的东西，都是落地时被真实问题逼出来的：

- **`RHIRenderArea`**：Vulkan 的 `VkRenderingInfo::renderArea` 必须有明确矩形，不能只靠附件尺寸隐式推；D3D12 没这个概念，但能兑现成 clear 的矩形，所以它两端都成立。
- **`HasStencil`**：模板分量无法从 `RHIDepthStencilView` 推出。不显式声明的话，Vulkan 会对无模板格式挂 `pStencilAttachment`（校验层报错），D3D12 会对它设 `D3D12_CLEAR_FLAG_STENCIL`（同样非法）。

每个颜色附件独立描述 LoadOp/StoreOp，避免早期方案用单个 `ColorLoadOp` 错误地覆盖所有 MRT。

### 2.3 公共契约

1. `Draw / DrawIndexed` 必须位于 `BeginRendering` 与 `EndRendering` 之间；
2. Rendering 期间不允许对当前附件执行 ResourceBarrier，调用方必须先 `EndRendering`（**已强制**：两端 `ResourceBarrier` 入口 `ThrowIf(m_InProgressRendering)`）；
3. 后端不再通过 ResourceBarrier 隐式结束 Rendering（**已强制**：Vulkan 原先「遇 barrier 自动结束」的兜底已删除，改为抛异常）；
4. 推荐使用 `LoadOp::Clear` 完成进入 Rendering 时的清屏（**已落地**：两个测试都不再调用 `ClearRenderTargetView`）；
5. `ClearRenderTargetView / ClearDepthStencilView` 若保留，统一约定为仅在 Rendering 内有效（**当前状态**：Vulkan 的 `ClearRenderTargetView` 仍以 `vkCmdClearAttachments` 实现、要求 scope 内；D3D12 不限，后续需要统一）；
6. `EndRendering` 后清理当前附件、RenderArea 和相关临时缓存（**已落地**：`EndRendering` 内 clear，原 P2-6 闭环）；
7. PSO 的附件格式必须与当前 Rendering 的附件格式匹配（**未强制**：格式未进入 `RHIRenderingDesc`，暂时无法比对）。
8. 后缓冲当颜色附件时 `LoadOp` 只能是 `Clear` / `DontCare`（**已强制**，2026-12-07）：交换链后缓冲在 acquire 后内容未定义（Vulkan 侧转型就是从 `UNDEFINED` 起步、主动丢弃），所以 `Load` 无法表达「接着上一帧」。这条不写死会两端发散——D3D12 的 `PRESENT → RENDER_TARGET` 会保留内容，Vulkan 不会。实现方式：`RHIRenderTargetView` 增加 `IsSwapChainBackBuffer()`（由交换链建视图时置位），两端 `BeginRendering` 见到 `LoadOp::Load + 后缓冲` 直接抛异常并点名附件下标。`TestSwapChain` 里有一条负向用例守着它。

### 2.4 两端映射

**D3D12：**

- `BeginRendering` 设置 RTV/DSV；
- 根据 LoadOp 调用 ClearRenderTargetView 或 ClearDepthStencilView；
- StoreOp 暂无对应操作时至少保留公共语义，DontCare 只能作为优化提示；
- `EndRendering` 可以为空，但仍维护公共状态检查。

**Vulkan：**

- `BeginRendering` 构造 `VkRenderingAttachmentInfoKHR` 和 `VkRenderingInfoKHR`；
- LoadOp/StoreOp 直接映射；
- `EndRendering` 调用 `vkCmdEndRenderingKHR` 并清空缓存；
- Rendering 生命周期完全由调用方掌握：旧 `OMSetRenderTargets` 已删除，`ResourceBarrier` 也不再隐式结束 scope。

### 2.5 兼容迁移

分两步，不一次性破坏现有测试：

1. **兼容期（已结束）**：新接口加入后，旧 `OMSetRenderTargets` 曾短暂保留为兼容壳，在 Vulkan 上等价于「全部 `LoadOp::Load` 的 BeginRendering」；
2. **收敛期（已完成）**：`TestHelloTriangle`、`TestSwapChain` 都改为 `BeginRendering → Draw → EndRendering`；随后 `OMSetRenderTargets` **已从公共接口彻底删除**——D3D12 在 `BeginRendering` 内直接绑定描述符句柄，Vulkan 侧不再有第二条隐式路径。绑定渲染目标从此只有一个入口。

迁移后的帧内顺序应类似：

```text
AcquireNextImage
BeginRecording
Present → RenderTarget
BeginRendering（LoadOp::Clear）
设置 RootSignature / PSO / VB / Viewport / Scissor
Draw
EndRendering
RenderTarget → Present
EndRecording
Execute / Present
```

---

## 3. 第二优先级：View 创建表达完整语义

### 3.1 当前问题

纹理 SRV/UAV/RTV/DSV 创建只有资源指针和少量类型信息，缺少：

- View Dimension；
- Format 覆盖；
- FirstMip / NumMips；
- FirstLayer / NumLayers；
- 深度与 stencil aspect。

因此后端无法可靠创建原生 View，只能分配槽位。Sampler 入口也不能只分配槽位而不创建真正的采样器。

### 3.2 公共描述

先定义统一的子资源哨兵：

```cpp
static constexpr uint32_t RHI_ALL_SUBRESOURCES = 0xFFFFFFFFu;
```

纹理 View 描述采用跨 API 中性的字段：

```cpp
enum class RHITextureViewType : uint8_t
{
    Texture1D = 0,
    Texture1DArray,
    Texture2D,
    Texture2DArray,
    TextureCube,
    Texture3D
};

struct TextureViewDesc
{
    RHITextureViewType ViewType = RHITextureViewType::Texture2D;
    RHITextureFormat Format = RHITextureFormat::Unknown; // 沿用资源格式
    uint32_t FirstMip = 0;
    uint32_t NumMips = RHI_ALL_SUBRESOURCES;
    uint32_t FirstLayer = 0;
    uint32_t NumLayers = RHI_ALL_SUBRESOURCES;
};
```

Buffer View 后续同样需要 Offset、Size、Stride 等描述，不能默认所有 Buffer 都是从 0 开始的 StructuredBuffer。

迁移期可以给 `TextureViewDesc` 使用默认尾参，以减少调用方改动；但默认参数只用于兼容，不应成为长期依赖“资源恰好是 2D、单一格式”的理由。

### 3.3 后端职责

- D3D12：创建真实的 CBV/SRV/UAV/RTV/DSV/Sampler，纹理描述符进入 Standard Heap 而不是 Sampler Heap；
- Vulkan：创建并持有 `VkImageView` / `VkSampler`，再写入对应 Descriptor Set；
- RTV/DSV 在 Vulkan 中只作为附件 ImageView，不创建无意义的 SRV Descriptor Set；
- View 对象必须持有其依赖资源或引用，避免 View 存活而底层 Buffer、Image、Sampler 已销毁。

`RHI_ALL_SUBRESOURCES` 在后端分别转换为 `VK_REMAINING_MIP_LEVELS / VK_REMAINING_ARRAY_LAYERS` 或 D3D12 的对应哨兵，不能把 `0xFFFFFFFF` 直接当普通数量使用。

---

## 4. 第三优先级：资源绑定先修实现，再决定是否改公共模型

### 4.1 本轮不立即新增一套 ResourceSet API

当前 `RootSignatureDesc` 已包含 DescriptorTable、RangeType、NumDescriptors、ShaderRegister、RegisterSpace 和 Offset 等布局信息。应先验证这些信息是否足够支撑两个后端，而不是同时维护“RootSignature”和“ResourceLayout”两套平行描述。

近期保留：

- `RootSignatureDesc` 作为公共资源布局；
- DescriptorTable 作为公共绑定单位；
- Constants 作为公共 Push Constant/Root Constants 快速路径；
- 公共头不出现 Vulkan 的 set 数字和原生 Descriptor 类型。

这并不妨碍以后把内部类命名成更中立的 ResourceLayout，但改名不是当前优先级。

### 4.2 Vulkan 必须先修复表级绑定

当前 Vulkan 按“一资源一 Set、Binding 固定 0”模拟描述符堆，绑定时还存在固定读取 `{Standard, 0}` 和忽略 Offset 的问题。应改为：

1. 根据当前 RootSignature 的 DescriptorTable 找到目标 SetLayout；
2. 解析 `OffsetInDescriptorsFromTableStart`，包括 Append 哨兵，不能直接当作数组下标；
3. 根据 Range 的 ShaderRegister、Type 和数量生成 `VkWriteDescriptorSet`；
4. 按表分配或缓存 DescriptorSet，而不是永远绑定 0 号资源；
5. 缓存键至少包含 SetLayout、真实首槽位和表布局；
6. 资源槽位释放时失效相关缓存；
7. DescriptorSet 的销毁或重置必须等待引用它的 GPU 工作完成。

这一步原则上不需要修改公共 `Set*RootDescriptorTable` 签名。

### 4.3 Root CBV/SRV/UAV 的处理

直接传 GPU Virtual Address 是 D3D12 的自然能力，但不是 Vulkan 的通用能力。可选策略按优先级为：

1. **公共语义改为 Buffer + 字节 Offset**，D3D12 内部再计算 GPU Virtual Address；
2. Vulkan 使用每个根描述符一张 1-binding Set 的缓存路径作为通用回退；
3. 支持 `VK_KHR_push_descriptor` 时作为可选加速，不作为公共正确性的前提；
4. 不在每帧无条件更新仍可能被 GPU 使用的同一 DescriptorSet。

旧的 `uint64_t gpuVirtualAddress` 接口可以短期保留用于兼容，但不应继续扩张为其他公共绑定接口的通用模式。

### 4.4 SetDescriptorHeaps 的定位

`SetDescriptorHeaps` 对 D3D12 是必要操作，对 Vulkan 没有对应概念。短期可以保留并让 Vulkan 空实现，但公共文档必须明确：

- 它不是“所有后端都会维护的当前 Heap 状态”；
- Vulkan 的 Pool/Set 管理完全在后端内部；
- 长期若引入更中立的绑定对象，应把该调用降为 D3D12 后端细节，而不是强迫 Vulkan 模拟 Heap。

---

## 5. 动态状态与 PSO：按真正共同能力定义

### 5.1 不能把 D3D12 的所有状态都声明为动态

早期方案把完整 Blend 和 DepthStencil 都写成“每条命令可改”，这对 D3D12 并不成立：

- D3D12 的完整 BlendState、DepthStencilState、RasterizerState 属于 PSO；
- D3D12 可以动态设置 BlendFactor 和 StencilRef，但不能通过 `OMSetBlendState` 替换完整 PSO 混合状态；
- D3D12 的 PrimitiveTopologyType 也属于 PSO，命令列表只能在兼容的拓扑类别内设置具体拓扑。

公共层如果选择让完整 Blend/DepthStencil 看起来动态，就必须由后端透明地查找或重建 PSO，而不能假设 D3D12 有原生调用。

### 5.2 推荐的共同契约

**默认静态，进入 PSO：**

- Shader Stage；
- Vertex Input Layout；
- BlendState；
- RasterizerState；
- DepthStencilState；
- PrimitiveTopologyType；
- RenderTarget / DepthStencil Format。

**默认可动态：**

- Viewport；
- Scissor；
- BlendFactor；
- StencilRef。

**按能力和 PSO 类型受限：**

- 具体 PrimitiveTopology；
- Vulkan PatchList 还需要匹配的 Tessellation 状态。

现有 `OMSetBlendState / OMSetDepthStencilState` 已在 2026-12-05 从公共接口删除（见 5.4）。理由不是“暂时没实现”，而是**D3D12 完全没有对应能力**：完整 Blend/DepthStencil 只能编进 PSO，命令级仅剩 `OMSetBlendFactor` 与 `OMSetStencilRef` 两个参数级入口。保留它们等于让公共层承诺一个只有 Vulkan 配合扩展才能兑现的能力。

### 5.3 当前实现状态

- **D3D12 的 Blend/Rasterizer/DepthStencil 转换已完成**：`ConvertBlendState` / `ConvertRasterizerState` / `ConvertDepthStencilState` 按描述逐字段映射，枚举一律用 `switch` 显式转换，不用 `static_cast`（两边数值顺序不同）；
- **D3D12 的 `PrimitiveTopologyType` 仍写死 `TRIANGLE`**，尚未从公共描述推导，属于现存缺口；
- **Vulkan 的 Rasterization / DepthStencil / ColorBlend / Multisample 已按描述填充**，与 D3D12 共用同一套字段语义；
- **两端的 `ClearDepthStencilView` 仍为空**，是深度链路最后一个空函数；
- **两端都没有纹理创建入口**（`Device` 没有 `CreateTexture`），`CreateDSVHeapDescriptorView` 只 `Allocate()` 一个槽位、不创建真正的 DSV / `VkImageView`。因此当前**无法构造深度缓冲**，这是 3D 渲染的前置阻塞项；
- **Vulkan 的 IndexBuffer 仍为空**，动态 Viewport/Scissor 的 PSO 声明与命令侧已配套。

### 5.4 固定功能状态改用值语义（已落地）

#### 5.4.1 删除三个空状态类

`RHIRasterizerState / RHIBlendState / RHIDepthStencilState` 及其后端子类（`RasterizerStateD3D12`、`BlendStateVulKan` 等）全部删除。依据：

- `D3D12_GRAPHICS_PIPELINE_STATE_DESC` 里 `BlendState / RasterizerState / DepthStencilState` 都是**值**字段，不存在 `ID3D12DepthStencilState` 这类对象；
- `VkGraphicsPipelineCreateInfo` 同理，`VkPipelineDepthStencilStateCreateInfo` 按值嵌入；
- 三个类都没有字段、没有创建入口，永远只能是 `nullptr`，即使造出对象也只能被读一次然后展开成值。

它们与 `OMSetBlendState / OMSetDepthStencilState` 同源，都是 D3D11「状态对象 + 运行时绑定」模型的残留。

#### 5.4.2 描述结构放入 `RHIDefinitions.h`

```cpp
struct RasterizerStateDesc;      // FillMode / CullMode / FrontCounterClockwise /
                                 // DepthBias / DepthBiasClamp / SlopeScaledDepthBias / DepthClipEnable
struct RenderTargetBlendDesc;    // 单 RT 混合配置 + ColorWriteMask
struct BlendStateDesc;           // AlphaToCoverage + IndependentBlend + RenderTarget[8]
struct StencilOpDesc;            // 单面模板操作 + StencilFunc
struct DepthStencilStateDesc;    // 深度开关 / 写开关 / 比较函数 + 模板 + 掩码
```

配套枚举加入 `RHITypes.h`：`RHIFillMode`、`RHICullMode`、`RHIBlendFactor`、`RHIBlendOp`、`RHIColorWriteMask`、`RHIStencilOp`。比较函数**不新造枚举**，用 `using RHICompareFunc = SamplerComparisonFunc;` 复用已有八值，它与 `D3D12_COMPARISON_FUNC`、`VkCompareOp` 顺序完全一致。

`GraphicsPipelineStateDesc` 相应改为：

```cpp
RasterizerStateDesc   RasterizerState{};
BlendStateDesc        BlendState{};
DepthStencilStateDesc DepthStencilState{};
```

字段名刻意与 D3D12 一致，后端转换几乎是逐行对应。

#### 5.4.3 光栅化描述只保留双向可表达字段

第一版按 D3D11/D3D12 混合模型写了 12 个字段，其中 5 个违反 1.3 第 5 条，已删除：

| 删除字段 | 原因 |
|---|---|
| `ScissorEnable` | D3D11 独有，`D3D12_RASTERIZER_DESC` 无此成员；D3D12 恒定应用 scissor |
| `LineWidth` | D3D12 无此字段，线宽恒为 1.0 |
| `MultisampleEnable` | D3D12 的 MSAA 由 `SampleDesc.Count` 决定，此字段只选择线光栅化算法 |
| `AntialiasedLineEnable` | 同上，且 Vulkan 侧需 `VK_EXT_line_rasterization` |
| `DepthBiasEnable` | D3D12 无此概念，偏移由 `DepthBias`/`SlopeScaledDepthBias` 是否为零决定；保留会造成“开关开了但数值全零”这种 D3D12 无法表达的状态 |

最终 7 个字段对 7 条映射，没有一条是“忽略”或“补默认值”。`DepthClipEnable` 映射到 Vulkan 的 `depthClampEnable = !DepthClipEnable`，是同一概念的两个名字，不是缺字段补齐。

#### 5.4.4 矛盾配置抛异常，不做静默修正

早期实现提供一个 `ResolveDepthStencilState`，在“想要深度测试但没有深度格式”时自动把测试关掉。这个做法被否决：它会掩盖调用方错误，而且一旦两端各自“修正”的规则不同，就会出现 D3D12 关了、Vulkan 没关。

改为校验式接口：

```cpp
inline void ValidateDepthStencilState(const GraphicsPipelineStateDesc& Desc);
```

两端在 `Initialize` 第一行调用，校验通过后**原样转换，一个字段都不改**。当前拦截四类矛盾：

1. `DepthStencilFormat` 非 `Unknown` 但不是深度格式；
2. `DepthEnable == true` 但 `DepthStencilFormat == Unknown`；
3. `DepthEnable == false` 但 `DepthWriteEnable == true`（API 合法但必然是用错了）；
4. `StencilEnable == true` 但没有深度格式，或格式不含模板分量。

报错信息直接点名字段，例如：

```text
GraphicsPipelineStateDesc: DepthStencilState.DepthEnable is true but DepthStencilFormat is Unknown;
declare a depth format or set DepthEnable to false
```

这条校验上线后立刻暴露了 `TestHelloTriangle` 自身的错误配置：它声明 `DepthStencilFormat = Unknown` 却依赖 `DepthEnable` 的默认 `true`。这正是 D3D12 校验层 ID 680 的成因。测试已改为显式关闭。

---

## 6. Barrier 保持状态抽象，不再造一套 Access 枚举

当前 `RHIResourceState` 已经能够作为中间层资源用途描述：

- D3D12 转为 `D3D12_RESOURCE_STATES`；
- Vulkan 转为 `VkImageLayout + VkAccessFlags + VkPipelineStageFlags`。

这是合理的后端翻译，不需要再把 Vulkan 的 Stage/Access 全部搬到公共层，也不新增一套平行的 `RHIResourceAccess`。

本轮只补齐契约：

1. `RHI_ALL_SUBRESOURCES` 与默认值统一；
2. Texture 创建时明确 InitialState；
3. Vulkan 首次使用且旧内容不需要保留时才使用 `VK_IMAGE_LAYOUT_UNDEFINED`；
4. 不再用 SwapChain 专用 FirstUse 标志替代通用资源状态；
5. 深度与 stencil aspect 按真实格式分别计算；
6. Rendering 活跃期间不隐式插入 Barrier；
7. Buffer 与 Texture 的 Barrier 语义分别验证，不强行假设二者完全同构。

未来若出现自动状态跟踪需求，可以另开方案；本轮不把显式 Barrier 改成全局自动同步系统。

---

## 7. 资源描述、Map 和生命周期

这些调整与“中间层接口”直接相关，但可以独立推进。

### 7.1 CreateBuffer 不修改调用方描述

`Device::CreateBuffer` 应收回到 `const BufferDesc&`。ConstantBuffer 的 256 字节对齐属于后端实现，后端应复制描述后调整内部尺寸，而不是写回调用方对象。

同时修复：

- 使用 `EnumHasAnyFlags` 判断 ConstantBuffer，不能只做枚举相等比较；
- 初始数据复制只读取调用方提供的原始字节数，不能按对齐后的分配尺寸越界读取；
- Default Heap 上传可以暂时保持同步实现，后续再改异步上传，不与公共接口调整混在一起。

### 7.2 Map/Unmap 范围

建议公共接口支持：

```cpp
virtual void* Map(uint64_t Offset = 0, uint64_t Size = 0) = 0;
virtual void  Unmap(uint64_t Offset = 0, uint64_t Size = 0) = 0;
```

其中 Size 为 0 表示到资源末尾。后端分别落实 D3D12 Read/Write Range 和 Vulkan 非 Coherent 内存的 Flush/Invalidate；对齐要求由后端处理。

### 7.3 GPU 延迟销毁

`shared_ptr` 只管理 CPU 引用，不代表 GPU 已使用完毕。DescriptorSet、ImageView、Sampler、Buffer 和交换链相关资源的销毁必须与帧 Fence 或延迟销毁队列关联。

这是资源生命周期问题，不要求把 Fence 暴露到所有公共创建接口中；优先在后端内部解决。

---

## 8. 实施顺序

| 里程碑 | 内容 | 公共接口变化 | 完成判据 | 现状（2026-12-05） |
|---|---|---|---|---|
| M0 | 固定本文契约，更新问题清单对应状态 | 无 | 双后端对 Rendering、View、静态/动态状态的理解一致 | **部分完成**：静态/动态边界与状态值语义已落地（5.4、11） |
| M1 | 增加 `BeginRendering / EndRendering`，保留旧路径兼容 | 新增两个命令 | 两端编译；HelloTriangle 可逐步迁移；Vulkan 不再依赖 Barrier 隐式结束 Rendering | **已完成（2026-12-06）**：接口落地、两个测试已迁移、Barrier 内不再隐式结束 |
| M2 | 增加 View 描述，落实 Texture/Sampler/RTV/DSV 创建 | 增描述结构和参数 | SRV 能读取真实纹理；RTV/DSV 原生 View 非空；Mip/Layer/Aspect 正确 | **部分完成（2026-12-07）**：`Device::CreateTexture` 两端落地（§11.7），纹理资源可造；View 创建仍是占槽（N16） |
| M3 | 修复 Vulkan 表级 DescriptorSet、Offset、缓存和根描述符回退 | 原则上不改表绑定签名 | 多 Table、多 SRV、非零 Offset 和第二个资源均能正确绑定 | 未开始 |
| M4 | 收敛 PSO 静态/动态状态，补 IndexBuffer 和 ClearDepthStencil | 以契约和描述补充为主 | D3D12/Vulkan 对同一绘制状态有一致结果，校验层无相关错误 | **状态部分完成**：转换与校验已落地；IndexBuffer、ClearDepthStencilView、TopologyType 仍缺 |
| M5 | 统一子资源、InitialState、CreateBuffer const、Map 范围 | 小规模签名和默认值调整 | 回读、上传、首次 Barrier、子资源和 ConstantBuffer 测试通过 | 未开始 |
| M6 | 删除 Rendering 和 Root Descriptor 的兼容旧路径 | 删除已弃用接口 | 仓库调用方全部使用新契约，无双套语义继续漂移 | 未开始 |

> 表格新增“现状”列，口径为 2026-12-05、HEAD `f862722`。M4 的状态部分已在本轮完成，这是当前唯一有实质推进的里程碑。

M2、M3 和 M5 的部分工作可以并行，但 M1 的公共 Rendering 契约应先确定，避免继续扩大隐式行为。

---

## 9. 验收重点

### Rendering

- [x] 两端使用相同的 `BeginRendering / EndRendering` 调用序列（2026-12-06 落地，`TestHelloTriangle` 与 `TestSwapChain` 双后端实跑通过）；
- [x] 连续两次 BeginRendering 不会复用上一帧附件和 RenderArea（`EndRendering` 清空附件缓存，原 P2-6 已闭环）；
- [x] Rendering 内错误插入附件 Barrier 能被发现（两端 `ResourceBarrier` 均 `ThrowIf` 抛异常）；
- [x] LoadOp::Clear 行为有明确测试（原 Clear 调用已由描述取代，两测试均改用 `LoadOp::Clear`）；
- [ ] `DontCare` 的 StoreOp 在两端行为一致（**部分满足**：Vulkan 真实丢弃，D3D12 无对应表达，保守保留内容）；
- [ ] PSO 与当前附件格式不匹配时给出错误（**未满足**：`RHITextureFormat` 未进入 Rendering 描述，暂时无从比对）。

### View 与绑定

- [ ] 一张包含至少 3 个 SRV 的表能够读取每一个元素；
- [ ] 非零 Table Offset 不会仍绑定到 0 号槽位；
- [ ] 两张 DescriptorTable 不会落到同一个 DescriptorSet；
- [ ] 纹理 View 的 Format、Mip、Layer、Aspect 与描述一致；
- [ ] Root CBV/SRV/UAV 在无 Push Descriptor 扩展时仍有正确回退；
- [ ] 释放或复用槽位不会使 GPU 正在使用的 DescriptorSet 失效。

### PSO 与资源

- [x] D3D12 不再忽略调用方 Blend/Rasterizer/DepthStencil 描述（2026-12-05 已实现并双后端实跑）；
- [x] 矛盾状态配置由 `ValidateDepthStencilState` 抛异常，不再静默修正；
- [x] 动态状态与 PSO 静态状态的边界和文档一致：完整状态进入 PSO，命令级只保留 Viewport/Scissor/BlendFactor/StencilRef；
- [ ] IndexBuffer、ClearDepthStencilView 在两端可用（**未满足**：两端 `ClearDepthStencilView` 为空，Vulkan `IASetIndexBuffer` 为空）；
- [ ] 能真正创建并使用深度缓冲（**部分满足**：纹理已能创建（§11.7），`CreateDSVHeapDescriptorView` 仍只占槽、`ClearDepthStencilView` 仍为空）；
- [ ] D3D12 的 `PrimitiveTopologyType` 从公共描述推导（**未满足**：仍写死 `TRIANGLE`）；
- [ ] 首次和后续 Barrier 的 Layout/State 均正确；
- [ ] ConstantBuffer 对齐不修改调用方 Desc，也不越界读取初始数据；
- [ ] Map/Unmap 范围与非 Coherent 内存路径有覆盖。

---

## 10. 明确不做

1. **不重写整套 RHI。** Device、CommandList、Queue、PSO、资源分类和状态 Barrier 的主体继续保留。
2. **不把 Vulkan 原生概念直接搬进公共头。** 公共层不出现 `VkDescriptorSet`、`VkImageLayout`、原生 Stage/Access 或 D3D12 句柄。
3. **不为显得中立而批量改名。** 先统一行为，再决定是否调整命名。
4. **不立刻增加第二套 ResourceLayout/ResourceSet 描述。** 先用现有 RootSignatureDesc 修复 Vulkan，确有表达缺口后再单独评审。
5. **不要求 Vulkan 模拟 D3D12 的每一个实现细节。** Heap、GPU Virtual Address 等尽量下沉到后端。
6. **不把完整 Blend/DepthStencil 错当成 D3D12 原生动态状态。** 如需动态外观，必须明确是 PSO 缓存模拟。
7. **不新增平行的 ResourceAccess 状态系统。** 继续复用 RHIResourceState。
8. **不在本轮扩展 Bindless、多 GPU、Mesh Shader 或自动同步系统。** 这些不应阻塞当前公共语义收敛。
9. **不继续维护大量易过期的逐行号“当前状态”快照。** 具体落地状态在提交和问题清单中更新，本文保持方向稳定。
10. **不替调用方修正配置。** 参数矛盾一律抛异常并点名字段，不做“猜意图”的静默降级——静默修正会让同一个错误在两端被修正成不同的结果。

---

## 11. 本轮已落地（2026-12-05，HEAD `f862722`）

以下内容不是方案，而是已经在代码里并经过构建与运行验证的现状。

### 11.1 公共接口变化

| 变化 | 内容 |
|---|---|
| 删除 | `OMSetDepthStencilState`、`OMSetBlendState`（含两端 `override` 与空实现） |
| 删除 | `RHIRasterizerState`、`RHIBlendState`、`RHIDepthStencilState` 及两端的空子类 |
| 新增 | `RasterizerStateDesc`、`RenderTargetBlendDesc`、`BlendStateDesc`、`StencilOpDesc`、`DepthStencilStateDesc`（`RHIDefinitions.h`） |
| 新增 | `RHIFillMode`、`RHICullMode`、`RHIBlendFactor`、`RHIBlendOp`、`RHIColorWriteMask`、`RHIStencilOp`、`using RHICompareFunc`（`RHITypes.h`） |
| 新增 | `ValidateDepthStencilState`（`RHIPipelineState.h`，inline，抛 `std::runtime_error`） |
| 变更 | `GraphicsPipelineStateDesc` 的三个状态指针改为值类型字段 |

### 11.2 后端实现

- **D3D12**：补齐 8 个转换函数（FillMode / CullMode / ComparisonFunc / StencilOp / BlendFactor / BlendOp / RenderTargetBlend / 三个主转换）；
- **Vulkan**：补齐 5 个 `ToVk*` 映射，接上 `depthClampEnable`、`frontFace`、`alphaToCoverageEnable`、`IndependentBlendEnable`、逐 RT 混合、模板前后两面；
- **两端一致**：`ResolveDepthStencilState` 已不存在，`ValidateDepthStencilState` 在 `Initialize` 入口统一调用。

### 11.3 着色器编译器（同一基线，前序轮次落地）

- 公共层收敛为 `RHIModule::CreateShaderCompiler()` + `IShaderCompiler::BuildShaderArtifacts(const ShaderBuildRequest&) -> ShaderBuildOutput`；
- 内部由继承树改为组合：`ShaderCompiler` 持有 `CompilerContext`（DXC COM 对象 + 后端策略）、`DxcCompiler`、`SPIRVReflector`；
- 删除 `BeginCompiler/EndCompiler`、`thread_local IShaderCompiler*`、各单例与 `Internal::GetCompilerContext()` 补丁；
- DXC 升级到 1.10（`1.10.2611.19`），引入 `Internal/DxcCompat.h` 做平台桥接：Windows 侧保留 `<windows.h>`（`dxcapi.h` 依赖它提供 `HRESULT`/`GUID`/SAL），POSIX 侧靠 `dxcapi.h` 自动拉 `WinAdapter.h`；COM 对象统一用 `DxcPtr = std::unique_ptr<T, DxcReleaser>` 管理，不再出现 `Microsoft::WRL::ComPtr`；
- 按需求未引入 `dxil.dll` / `libdxil`：实测 `dxcompiler.dll` 的导入表不含 `dxil.dll`，把 `dxil.dll` 改名后编译仍成功，仅跳过官方 DXIL 校验。

### 11.4 验证记录

```text
构建：Debug 全量通过（Core / RHI / D3D12RHI / VulKanRHI / 4 个测试目标）
TestHelloTriangle：Vulkan Passed、D3D12 Passed，无 D3D12 校验层警告（ID 680 已消失）
TestSwapChain：2/2 passed
TestBufferCopy：1/1 passed
TestShaderCompile：D3D12 DXIL、Vulkan SPIR-V、三线程并发、文件/内存源码、反射全部通过
```

### 11.5 显式渲染范围（2026-12-06 追加）

M1 已落地，这是本轮唯一新增的公共接口：

| 层面 | 变化 |
|---|---|
| 公共枚举 | `RHILoadOp`、`RHIStoreOp`（`RHITypes.h`） |
| 公共描述 | `RHIRenderArea`、`RHIRenderAttachmentDesc`、`RHIDepthStencilAttachmentDesc`、`RHIRenderingDesc`（`RHIDefinitions.h`） |
| 公共命令 | `BeginRendering(const RHIRenderingDesc&)`、`EndRendering()`（`RHICommandList.h`） |
| D3D12 | 绑定视图后按 `LoadOp::Clear` 发 `ClearRenderTargetView` / `ClearDepthStencilView`；`EndRendering` 只维护配对状态 |
| Vulkan | 直接构造 `VkRenderingAttachmentInfoKHR` + `VkRenderingInfoKHR`；`HasStencil` 为真时才挂 `pStencilAttachment` |
| 契约收紧 | 两端 `ResourceBarrier` 在 scope 内调用直接抛异常；Vulkan 原先「Barrier 偷偷 EndRendering」已删除 |
| 旧路径 | `OMSetRenderTargets` **已删除**（2026-12-06）。它是唯一一个在两端语义都不同的接口：D3D12 只设状态、Vulkan 隐式开 pass。公共层只保留 `BeginRendering`，D3D12 的绑定逻辑内联在其中 |
| 视图尺寸 | `RHIRenderTargetView` / `RHIDepthStencilView` 的构造现在必填宽高（`RHIResource.h`），两端从 `TextureDesc` 填入。此前只有 Vulkan 私存尺寸，D3D12 的视图只有句柄，导致「RT 尺寸一致」「深度尺寸匹配」「RenderArea 越界」三项校验只有 Vulkan 能算 |

验证：`TestHelloTriangle`（Vulkan + D3D12）、`TestSwapChain` 均已改用新接口并实跑通过，校验层无新增 error。

### 11.6 下一步的真实阻塞

深度链路距离“能用”还差三件，按依赖顺序（对应[问题清单](MagicRHI-问题清单.md)的 N15、N16、P1-5/P1-16）：

1. ~~`Device::CreateTexture(const TextureDesc&)`~~ —— **已完成（2026-12-07，见 §11.7）**；
2. `CreateDSVHeapDescriptorView` 真正创建 DSV / `VkImageView`，而不是只 `Allocate()` 槽位（N16）——**现在这是第一步**；
3. `ClearDepthStencilView` 两端实现（D3D12 一行 `ClearDepthStencilView`；Vulkan 需 `vkCmdClearAttachments` + `VK_IMAGE_ASPECT_DEPTH_BIT`，且 `loadOp` 必须是 `LOAD`）。

三项之外还有一个不等人的小项：D3D12 的 `PrimitiveTopologyType` 仍写死 `TRIANGLE`（问题清单 P1-7），改动点就在刚重写的 PSO 转换函数附近。

### 11.7 纹理创建（2026-12-07 追加）

N15 的最小闭环：`Device` 有了纹理创建入口，但**只创建资源、不创建任何视图**。

| 层面 | 变化 |
|---|---|
| 公共枚举 | `TextureUsage`（`RHITypes.h`）：`None` / `ShaderResource` / `RenderTarget` / `DepthStencil` / `UnorderedAccess` / `CopySource` / `CopyDest`，按位取或 |
| 公共描述 | `TextureDesc` 追加 `Usage`、`InitialState`（`RHIDefinitions.h`）；`GetMaxTextureMipLevels` 提到公共层，两端共用同一上限 |
| 公共命令 | `Device::CreateTexture(const TextureDesc&) -> std::shared_ptr<RHITexture>`、`Device::DeleteTexture(std::shared_ptr<RHITexture>&)` |
| D3D12 | `CreateCommittedResource`（`D3D12_HEAP_TYPE_DEFAULT`），`InitialState` 直接作为创建设置；状态转换函数提到 `Internal/D3D12StateConversion.h`，与 `ResourceBarrier` 共用一份 |
| Vulkan | `vkCreateImage`（`initialLayout = UNDEFINED`）+ `vkGetImageMemoryRequirements` + `vkBindImageMemory`（`DEVICE_LOCAL`）；`TextureVulKan` 补 `VkFormat` 与「layout 是否已初始化」标志 |
| 初始 layout | **创建即转换**：`CreateTexture` 在 `vkBindImageMemory` 之后立刻录一次 `UNDEFINED → 声明状态` 的 barrier 并提交，调用方拿到手就是可用状态。代价是每次创建多一次 submit，换来 `ResourceBarrier` 里不再有「首帧特判」这种调用方看不见的规则。D3D12 本来就能在 `CreateCommittedResource` 里直接给 `RENDER_TARGET` / `DEPTH_WRITE`，两端语义一致 |
| 交换链后缓冲 | 展示图像只能在 acquire 与 present 之间被触碰，**创建时转换是非法的**（校验层会直接报错），因此改在 `AcquireNextImage` 成功后立刻录 `UNDEFINED → PRESENT_SRC_KHR` 并单独提交。这需要一对额外的二进制信号量：转换提交等 acquire 信号量、帧提交等转换信号量（同一信号量不能被等两次） |
| aspect | 抽成 `Internal/VulkanStateConversion.h` 的 `GetImageAspectMask(RHITextureFormat)`（P1-18 的前半）：`D16/D32` 只取 `DEPTH_BIT`，`D24S8/D32S8` 才带 `STENCIL_BIT`；同一头文件里的 `ConvertToVkImageLayout/AccessFlags/PipelineStageFlags` 由 `ResourceBarrier` 与创建路径共用 |

校验统一放在公共契约里，两端各实现一遍同一套规则，**全部抛异常并点名字段，不做静默修正**：`Usage` 为空；`RenderTarget` 与 `DepthStencil` 同时出现；深度格式当 RT、颜色格式当 DS（格式与用途不符）；深度格式要求 UAV；压缩格式做附件；`MipLevels` 超过 `GetMaxTextureMipLevels`；`SampleCount` 不是 2 的幂；3D 纹理做附件；MSAA 纹理做附件；`InitialState` 与 `Usage` 不一致。

不做：3D 纹理附件、MSAA 附件、mip 自动生成、初始数据上传、bindless 句柄（`RHITexture` 还没有这一字段）。

验证：新增 `TestTextureCreate`（`Tests/TestTextureCreate`）——建 256×256 RGBA8（RT/`InitialState=RenderTarget`）与 256×256 `D32_FLOAT`（DS/`InitialState=DepthWrite`），各做一次状态转换并 `WaitForGPU`，再用五组非法描述断言抛异常；D3D12 与 Vulkan 双通过。回归：`TestHelloTriangle` 2/2、`TestSwapChain` 2/2、`TestBufferCopy` 1/1、`TestShaderCompile` 通过。

顺手修掉一个阻塞上面这组验证的 Vulkan bug：`GraphicsCommandQueueVulKan::ExecuteCommandLists` 原先无条件提交 1 个 image-available 信号量与 1 个 back buffer 信号量。没有交换链时（离屏工作、只录 barrier 的测试）它们分别是 `VK_NULL_HANDLE` 和空 vector，`vkQueueSubmit` 不报错而是**挂死**。现在按 `SwapChain` / `Semaphore` / `imageIndex` 三者判定，无交换链时两个计数都是 0。

另外记一处容易踩的命名陷阱（两端行为一致，不是缺陷）：`GetBasicCommandQueue(RHICmdType::Graphics)` 在 D3D12 和 Vulkan 都返回 `nullptr`，图形队列只能通过 `GetFrameCommandQueue()` 拿到。新测试一开始就栽在这里。

---

## 12. 最终设计判断

这套 RHI 可以继续采用“D3D12 直接转发、Vulkan 负责翻译”的实现方式。中间层的关键不在于两端代码行数是否相似，而在于：

- 同一个公共调用在两端表达相同的生命周期；
- 公共层只暴露共同语义，不暴露后端实现细节；
- 无法直接支持的能力有明确回退或能力声明；
- 资源、View、Descriptor 和 GPU 工作的生命周期一致；
- 不用隐式副作用掩盖两种图形 API 的差异。

按这个标准，当前最重要的工作不是推翻 RootSignature 或 ResourceBarrier，而是先完成 **Rendering 显式化、View 描述补全、DescriptorTable 正确绑定、PSO 静态/动态状态收敛**。
