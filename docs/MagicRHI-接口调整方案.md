# Magic-RHI 接口调整方案（D3D12 / Vulkan 双后端）

> 基线：HEAD `4fc34e9`，`VERSION` 0.28.5.2（2026-12-21 复核）。
> 口径：**只写还没落地的调整方向与判据**。已经实现的不再展开，代码就是记录；只在需要说明缺口时点到已落地的部分。

---

## 0. 核心结论

公共层的建模方向不变：以 D3D12 语义为基准，Vulkan 翻译。

12-21 复核后，未闭合的摩擦点收敛为四处：

1. **描述符绑定还没有统一落点。** D3D12/Vulkan 的 `Set*RootDescriptorTable` 都是空实现，D3D12 `SetDescriptorHeaps` 也是空实现；Vulkan 的 `DescriptorHeapVulKan` 自建了一套按配额类型排 binding 的 `VkDescriptorSetLayout`，而 `RHIRootSignatureVulKan` 又按每个 `DescriptorTable` 建了一套 layout，二者尚未统一。根描述符在 Vulkan 上仍无实现（六个入口为 `TODO`）。
2. **描述符创建已落地，但纹理视图参数还不完整。** `RHIDescriptorView.h` 已有 `ConstantBufferViewDesc / ShaderResourceViewDesc / UnorderedAccessViewDesc / SamplerStateDesc`，双后端工厂也通过了测试；但纹理 SRV/UAV 仍使用"全部 mip、全部 layer（UAV 仅 mip 0）、沿用资源格式"的固定语义，`ShaderResourceViewDesc / UnorderedAccessViewDesc` 没有 Format 字段（texel buffer 被拒绝），RTV/DSV 则完全没有创建入口（旧占位类已删除）。
3. **离屏附件和上传通路缺失。** `RHIRenderingDesc` 仍不带附件格式，无法和 PSO 的 `RenderTargetFormats / DepthStencilFormat` 校验；`RHITexture` 没有 RTV/DSV 工厂；纹理没有 `InitialData`/`CopyBufferToTexture` 上传路径。
4. **动态状态的边界只在命令层面闭合，PSO 静态状态还有硬编码。** 固定功能状态已是值语义且删掉了空的 `RHIRasterizerState` 类；命令级拓扑切换已可用，但两端 PSO 的拓扑类型、MSAA sample count 仍写死，Vulkan PATCH 缺 tessellation state。

这四条的共同点没变：**都是"接口看起来能表达，后端悄悄做不到"**。公共层只暴露两端都能兑现的能力，是这一层唯一的长期约束。

---

## 1. 保留与调整的边界

### 1.1 三条标准

1. **保留**：所有 D3D12 能表达、Vulkan 也能翻译的概念——资源、描述符堆、表、根签名、PSO 静态状态、显式 barrier、显式 Rendering 范围。
2. **调整**：需要显式参数才能描述清楚的东西——视图格式/维度/mip/layer/aspect、上传/回读的 Map 范围、附件的 Load/Store 语义。
3. **砍掉**：D3D12 的隐式便利（`OMSetRenderTargets`、状态对象、隐式 barrier、自动 subresource 推导）。这些一旦进公共层，Vulkan 侧就要靠猜或者撒谎。

### 1.2 总览

只列还要动的部分。

| 项目 | 现状 | 调整方向 |
|---|---|---|
| 描述符堆与根签名的绑定关系 | 两端 `Set*RootDescriptorTable` 与 D3D12 `SetDescriptorHeaps` 都是空实现；VK 堆 layout 与根签名 per-table layout 两套未统一 | 先定 layout 归属与映射，再补两端绑定；`RHIDescriptorSlot` 的 `Type/Index` 必须能定位到表内 GPU handle / `vkCmdBindDescriptorSets` 的 set 与 binding+offset |
| 根 CBV/SRV/UAV | VK 六个入口仍是 `TODO`，`BufferVulKan::GetGPUVirtualAddress` 恒 0 | 三选一：每 root 参数一个 1-binding set；`VK_KHR_push_descriptors`；或统一降到 table + 32bit constants 并立约束（短期推荐） |
| 纹理视图参数 | CBV/SRV/UAV/Sampler 创建已落地；纹理 SRV/UAV 无 Format/mip/layer 字段；texel buffer 配额可分配但工厂拒绝 | 引入 `TextureViewDesc`（format/mip/layer/aspect/维度），SRV/UAV/RTV/DSV 共用；SRV/UAV 描述补 Format 后放开 texel buffer，或先收掉配额枚举 |
| RTV/DSV | 公共 Device 无创建入口；旧 `DescriptorView*` 占位实现已删 | 按新描述符堆/槽位体系重新引入"从纹理创建 RTV/DSV"的工厂；深度/模板 aspect 必须显式判定 |
| 动态状态 / PSO | 命令级拓扑已可用；PSO 拓扑类型与 MSAA sample count 仍写死，Vulkan 缺 tessellation state | 拓扑类型（point/line/triangle/patch）和 sample count 进 PSO 描述；PATCH 配 `VkPipelineTessellationStateCreateInfo` |
| Rendering 附件格式 | `RHIRenderingDesc` 不带格式 | 带 `RenderTargetFormats[]` + `DepthStencilFormat`，用于与 PSO 比对 |
| 资源描述 const 化 | `CreateBuffer(BufferDesc&)` 非 const；`CreateTexture` 已是 const | 收成 `const BufferDesc&`，对齐只用于内部创建尺寸；同步修 `InitialData` 拷贝长度 |

### 1.3 准入标准

新增/调整一个接口前，五问全部能答"是"才进公共层：

1. 两个后端都能用**同一套参数**实现，不需要后端私有分支？
2. 配错时能**抛异常并点名字段**，而不是静默降级或让驱动兜底？
3. 语义能在注释里用两句话说清，且不依赖"调用顺序正确"这种隐含契约？
4. 没有它就写不出主流渲染流程（不是"方便"，是"写不出来"）？
5. 落地后能被现有测试或新增用例覆盖？

答不上第 1 条 → 归到后端私有能力，不进公共层。答不上第 2 条 → 先补校验再谈接口。

---

## 2. Rendering 余项

显式 `BeginRendering` / `EndRendering` + `RHILoadOp` / `RHIStoreOp` 的骨架已经在位，深度附件分支的消费者也在两端命令列表里，但还差两件事：

1. **附件格式不在描述里，PSO 与 Rendering 无法比对。** `RHIRenderingDesc` 目前只有 view 指针、Load/Store、RenderArea，PSO 的 `RenderTargetFormats` / `DepthStencilFormat` 无从校验。加上格式后，`BeginRendering` 入口逐槽比对，不匹配直接抛异常并点名第几个附件。
2. **没有可用的离屏 RTV/DSV 来源。** `BeginRendering` 的渲染目标目前只能是交换链后缓冲（或其 RTV），`ClearDepthStencilView` 需要真实 `RHIDepthStencilView` 才能有目标。RTV/DSV 工厂属于第 3 节视图描述的一部分，和格式校验一起落地。

配套约束（已在 `IsSwapChainBackBuffer()` 上强制）：后缓冲作为渲染目标时 `LoadOp` 只能是 `Clear` / `DontCare`，`Load` 会让上一帧内容与当前 PSO/视图状态错位。

---

## 3. 视图描述

### 3.1 已落地的部分（不再展开）

- `RHIDescriptorView.h` 定义了 `ConstantBufferViewDesc`、`ShaderResourceViewDesc`、`UnorderedAccessViewDesc`、`SamplerStateDesc`。
- `RHIDescriptorHeap` 提供 `CreateConstantBufferView / CreateShaderResourceView / CreateUnorderedAccessView / CreateSampler`，D3D12 与 Vulkan 均实现并通过正反测试。
- 槽位模型是 `RHIDescriptorSlot{Heap, Type, Index}`，槽位类型必须与配额类型一致：CBV 用 `UniformBuffer`，buffer SRV 用 `StorageBuffer`，texture SRV 用 `SampledImage`，texture UAV 用 `StorageImage`，Sampler 用 `Sampler`。
- 两端已对齐的基本规则：CBV 256 字节对齐/大小约束；raw buffer 4 字节对齐且 D3D12 按 DWORD 计 `FirstElement/NumElements`、格式 `DXGI_FORMAT_R32_TYPELESS`；structured buffer offset/size 按 stride 对齐；Vulkan buffer offset 额外检查 `minUniformBufferOffsetAlignment / minStorageBufferOffsetAlignment`。
- 当前固定语义：buffer 只支持 raw / structured；texture SRV 覆盖全部 mip + 全部 array layer，texture UAV 仅 mip 0 + 全部 layer；纹理沿用资源自身格式。

### 3.2 仍未落地的部分

**目标形状（放在 `RHIDescriptorView.h` 或相邻公共头）：**

```cpp
enum class TextureViewType { Texture1D, Texture2D, Texture2DArray, Texture3D, TextureCube };
enum class RHIImageAspect { Color, Depth, Stencil, DepthStencil };

struct TextureViewDesc
{
    TextureViewType viewType   = TextureViewType::Texture2D;
    RHITextureFormat format    = RHITextureFormat::Unknown; // Unknown = 用资源自身格式（debug 下提示）
    uint32_t baseMipLevel      = 0;
    uint32_t mipLevelCount     = 0;   // 0 = 到最后一个 mip
    uint32_t baseArrayLayer    = 0;
    uint32_t arrayLayerCount   = 0;   // 0 = 到最后一层
    RHIImageAspect aspect      = RHIImageAspect::Color;
};
```

原则：

- **纹理 SRV/UAV/RTV/DSV 都显式描述范围**：format、mip、layer、aspect 不再由后端猜；`ShaderResourceViewDesc / UnorderedAccessViewDesc` 在 Buffer/Texture 之外补 Format 或直接内嵌 `TextureViewDesc`，由落地顺序决定；
- **aspect 由调用方/格式规则说清**：D16/D32 的 depth-only 视图、D24S8/D32S8 的 depth+stencil 视图在 Vulkan 侧填 `VK_IMAGE_ASPECT_*`，D3D12 侧选对 SRV/UAV/DSV 维度；barrier 侧也才能正确填 `VkImageSubresourceRange`；
- **校验集中一处**：`viewType` 与资源 dimension 相容、`baseMip + count` 不越界、format 与资源 format 相容、aspect 与格式相容（`D16_UNORM` 给 `Color` 直接报错）；
- **RTV/DSV 工厂**：公共 `Device`（或 `RHITexture`）重新提供 `CreateRenderTargetView / CreateDepthStencilView`，接收 `const TextureViewDesc&`，返回/写入统一槽位句柄；D3D12 写 `CreateRenderTargetView / CreateDepthStencilView` 到描述符堆，Vulkan 建 `VkImageView`（颜色用 `COLOR_BIT`，深度/模板用 `GetImageAspectMask`）；同时明确视图销毁责任；
- **texel buffer**：`ShaderResourceViewDesc / UnorderedAccessViewDesc` 增加 Format 字段后，支持 D3D12 typed buffer / Vulkan `VkBufferView` + `UNIFORM_TEXEL_BUFFER / STORAGE_TEXEL_BUFFER`；在此之前不要把 texel 配额当可用能力暴露，或按 N17 从公共配额移除。

---

## 4. 绑定：两端都要补的连线

**均未落地。**

### 4.1 表级绑定与堆绑定

两端命令列表的 `SetGraphicsRootDescriptorTable` / `SetComputeRootDescriptorTable` 目前是空函数体；D3D12 的 `SetDescriptorHeaps` 也是空函数体。需要做的三件事：

1. **D3D12**：把 `RHIDescriptorHeap` 背后的 native resource heap / sampler heap 通过 `ID3D12GraphicsCommandList::SetDescriptorHeaps` 绑定（去重、按类型拆分）；表绑定时按 `RHIDescriptorSlot` 的 `Type` 与 `offsetInDescriptorsFromTableStart` 计算起始槽位，用 `GetGPUHandle` 得到 `D3D12_GPU_DESCRIPTOR_HANDLE` 并调用 `SetGraphicsRootDescriptorTable / SetComputeRootDescriptorTable`；
2. **Vulkan**：先解决 `DescriptorHeapVulKan` 与 `RHIRootSignatureVulKan` 的 layout 统一。两种可行方向：
   - **方向 A（推荐，改动小）**：根签名不再为每个 `DescriptorTable` 自建 layout，而是从 `DescriptorHeapVulKan` 的全局 set layout 派生/复用（`DescriptorTable` 只声明它使用哪一段 binding + 参数可见性），绑定时用 `vkCmdBindDescriptorSets` 绑定堆的全局 `VkDescriptorSet` 并按 table 偏移映射 set 内的 binding；
   - **方向 B**：保留根签名 per-table layout，让描述符堆按根签名的 layout 分配 set/写入描述符，`RHIDescriptorSlot` 增加 set/binding 映射。代价是描述符堆需要知道自己被哪些 PSO/根签名使用，分配生命周期更复杂。
3. **两端都要校验** `offsetInDescriptorsFromTableStart` 不越界、表参数类型与槽位类型匹配；不匹配抛异常并点名字段。

### 4.2 根描述符

三选一，按代价排序：

| 方案 | 代价 | 适用 |
|---|---|---|
| 每 root 参数一个 1-binding set | 每次绑定一次 `vkUpdateDescriptorSets`，可接受 | 参数数量少、不追求极致 |
| `VK_KHR_push_descriptors` | 零分配、绑定即命令，需设备支持并在 pipeline layout 加 `PUSH_DESCRIPTOR` 位 | 推荐方向（长期） |
| 统一降到 table + 32bit constants | 公共层最干净，但改变上层写法 | 想彻底统一语义时（短期推荐先立约束） |

无论选哪个，都要同时解决"buffer 拿不到 GPU 地址"——Vulkan 没有这个概念，`BufferVulKan::GetGPUVirtualAddress` 返回 0。短期先在公共头写清"Vulkan 后端不保证 GPU 虚拟地址有效"，避免上层拿它做算术。

---

## 5. PSO 静态状态与动态状态的边界

固定功能状态已经是值语义：`RHIDefinitions.h` 里放描述结构，PSO 创建时逐字段转成 `D3D12_*_DESC` / `VkPipeline*StateCreateInfo`，非法组合在 `ValidateDepthStencilState` 一类校验里直接抛异常并点名字段。这条路线保留。

### 5.1 判据

一个状态该进 PSO 还是该留命令列表，只看一条：**改它会触发管线重编译吗？**

- 会 → PSO 静态状态（rasterizer、blend、depthStencil、拓扑类型、RT 格式、sample count）；
- 不会 → 动态状态（viewport、scissor、stencil ref、blend factor、同拓扑类型下的具体拓扑）。

### 5.2 余项

- **拓扑**：类型（point/line/triangle/patch）进 PSO，具体拓扑（list/strip）进命令列表。目前两端 PSO 仍写死 `TRIANGLE` / `TRIANGLE_LIST`（D3D12 `psoDesc.PrimitiveTopologyType`、Vulkan `InputAssemblyState.topology`）；命令级 `IASetPrimitiveTopology` 已可用，但 PSO 校验层会在两者不一致时报错。
- **MSAA**：`GraphicsPipelineStateDesc` 没有 sample count，D3D12 `SampleDesc.Count` 和 Vulkan `multisampleState.rasterizationSamples` 都写死 1；需要随 `RHIRenderingDesc` 的附件 sample count 一起进 PSO 并校验。
- **Tessellation**：Vulkan 图形管线接受 HS/DS stage，但没有创建 `VkPipelineTessellationStateCreateInfo`（`patchControlPoints`），PATCH 拓扑和细分管线无法合法创建。
- **多 viewport**：Vulkan 当前 `viewportCount = 1`，需要切到 `VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT_EXT / SCISSOR_WITH_COUNT_EXT` 才能支持多视口。
- **索引缓冲**：两端已可用，绑定入口不带 `nullptr` 解绑语义（Vulkan 表达不了），`offset` 必须按索引宽度对齐。
- 动态状态不提供"查询当前值"的接口——查询会鼓励"先读再改"的写法，两端都要额外镜像状态。

---

## 6. Barrier

保留 `RHIResourceState` 的 D3D12 语义命名（`PRESENT` / `RENDER_TARGET` / `DEPTH_WRITE` / `DEPTH_READ` / `PIXEL_SHADER_RESOURCE` / `COPY_SOURCE` / `COPY_DEST` …）。Vulkan 侧的翻译已经集中到 `Internal/VulkanStateConversion.h`（`ConvertToVkImageLayout` / `ConvertToVkAccessFlags` / `ConvertToVkPipelineStageFlags` / `GetImageAspectMask`），任何新状态只在这一个文件里加映射。

`RHIResourceState::Undefined` 已按这条约定加入（layout→`VK_IMAGE_LAYOUT_UNDEFINED`、access→0、stage→`TOP_OF_PIPE`，D3D12 映射为 `COMMON`），用于"内容可丢弃"的路径。交换链 acquire 之后不再预录 transition 命令缓冲，后缓冲第一次使用时由调用方声明从 `Undefined` 出发。`TextureDesc::InitialState` 也已落地：D3D12 按它设置资源初始状态并校验 Usage，Vulkan 创建图像后设置初始布局。

还要处理的两点：

1. **aspect 从哪来。** barrier 目前不区分 image 的 aspect，靠"资源创建时是深度格式就当深度"的隐式规则。视图引入 `TextureViewDesc` 后，aspect 由视图说清，barrier 侧才能正确填 `VkImageSubresourceRange`；
2. **subresource 粒度。** 现在整资源一把转，mip 级并行写入（比如生成 mipmap 链）和上传单个 mip 需要按 mip/layer 转。这个能力属于"暂时够用、长期要补"，等纹理上传与 mipmap 生成一起做。

不做的事：自动推导资源状态、隐式插入 barrier、按访问记录做状态跟踪。谁用资源谁声明状态，声明错了就报错。

---

## 7. 资源描述 / Map / 生命周期

**部分未落地。**

1. **`BufferDesc` 全程 `const`。** `Device::CreateBuffer(BufferDesc& desc, ...)` 仍是非 const，后端借机就地改写调用方对象（对齐后把 `SizeInBytes` 改大），既让调用方 desc 被静默改掉，也没法传临时对象；还导致 `InitialData` 按放大后的尺寸拷贝而越界读（问题清单 P1-9）。改成 `const BufferDesc&`，对齐只影响内部创建尺寸。`CreateTexture(const TextureDesc&, ...)` 已是 const。
2. **`InitialState`。** `TextureDesc::InitialState` 已落地并有校验；`BufferDesc` 仍不带初始状态（缓冲走默认状态/由内存类型决定），若后续需要"建完即可用的 CPU buffer"语义再考虑补，不急着扩接口。
3. **Map 范围。** `Map()` / `Unmap()` 仍不带实际读写范围：Readback 在 `Map` 里声明读取范围，Upload 的 `Unmap` 报零字节写入（D3D12 `BufferD3D12::Unmap` 固定 `D3D12_RANGE(0, 0)`）。需要让调用方声明读取/写入范围；声明为零长度时按"整段"处理，但要在注释里写明这是便捷路径而非默认语义。
4. **生命周期。** 资源销毁要能等 GPU：至少 debug 下检查引用计数与在飞帧，避免"销毁了但命令还在跑"。同时约束后端内部：`CreateBuffer` 带 `InitialData` 时同步 `WaitForGPU`、`Shutdown` 先 reset 堆/队列再等待 GPU，都属于这一类问题（见问题清单 P2-4 / P2-10 / P2-11）。

---

## 8. 实施顺序

只看未完成的里程碑。

| 里程碑 | 内容 | 判据 |
|---|---|---|
| M2 余项 | 拓扑类型/MSAA/tessellation 进 PSO；离屏 RTV/DSV 工厂重做；`RHIRenderingDesc` 附件格式与 PSO 校验 | 能建离屏 RT + 深度纹理，清 1.0 后开深度测试画场景，两端一致 |
| M3 余项 | CBV/SRV/UAV/Sampler 工厂已落地；余 `TextureViewDesc`（format/mip/layer/aspect）、texel buffer（或收掉配额）、RTV/DSV 真建，加上传后采样验证 | 贴图能上传并被采样、能当 UAV 写，两端逐像素一致 |
| M4 | 两端描述符表绑定接线：先定 Vulkan 堆 layout 与根签名 layout 的方案，再补 `Set*RootDescriptorTable` / `SetDescriptorHeaps`；根描述符方案定案 | 一个 PSO 带两个表（第二个带非零偏移）能绑对，VK 无 layout 校验错误 |
| M5 | 子资源 barrier、Map 范围、`BufferDesc` const 化；`TextureDesc::InitialState` 已完成 | 上传/回读/子资源语义一致，ASan 无越界 |
| M6 | 描述符堆/池生命周期、关闭顺序、多交换链、Present 自愈（VMA/D3D12MA 分配与多帧 fence 已完成：Vulkan `MAX_FRAMES_IN_FLIGHT = 2`，信号量与 fence 已按帧/按图拆开） | 敢放进长时间运行的程序 |

当前第一顺位是 **M4 的描述符绑定接线** 与 **M2 的离屏 RTV/DSV**：前者决定已落地的 CBV/SRV/UAV/Sampler 能否真正上 GPU，后者决定深度与离屏渲染能否成立；两者都与纹理上传测试互为前置。

---

## 9. 待验收

只列尚未满足的。

- [ ] `TextureViewDesc` 落地后，D16/D32 纹理的 SRV aspect 由调用方指定，两后端一致
- [ ] 离屏渲染目标与深度/模板视图可从 `RHITexture` 创建；两端清 1.0 后读回一致（N16）
- [ ] PSO 附件格式与 `RHIRenderingDesc` 不匹配时抛异常并点名第几个附件
- [ ] 一个 PSO 带两个 descriptor table（第二个带非零偏移），两后端在 shader 中读到正确资源（含 Vulkan layout 统一方案验证）
- [ ] 根描述符方案定案后，`GetGPUVirtualAddress` 的返回值语义在公共头写清（Vulkan 不支持时明确说明/拒绝）
- [ ] `BufferDesc` 全程 `const`，能传临时对象；256 对齐 CB 带 `InitialData` 不越界读
- [ ] `Map` / `Unmap` 的实际范围能被驱动看到（D3D12 侧 Upload `Unmap` 现在报零字节）
- [ ] texel buffer 可用（Format 字段 + 两端视图实现）或从公共配额枚举移除
- [ ] PSO 拓扑类型/MSAA sample count/tessellation state 与描述一致，点/线/patch/MSAA 通过两端校验层
- [ ] 资源销毁后无校验层 use-after-free

---

## 10. 明确不做

1. D3D11 风格状态对象（`RHIRasterizerState` 那三个空类已经删掉，不再回来）；
2. 隐式 barrier、自动资源状态推导、按访问记录的状态跟踪；
3. D3D12 的 `OMSetRenderTargets` 语义（渲染目标只能通过显式 Rendering 范围绑定）；
4. 自动 subresource 推导（aspect/mip/layer 必须由视图描述说清）；
5. 跨后端"抹平"差异的容错——做不到就在创建时抛异常，不静默降级；
6. 隐式 GPU 同步（`WaitForGPU` 只能在明确的同步点出现，不藏在资源创建里）；
7. 多队列 / 异步计算（本期只做图形队列）；
8. 命令重排序与命令列表合并；
9. 资源别名（aliasing）与内存驻留管理（`Residency`）；
10. Shader 热重载。

---

## 11. 最终判断

公共层的骨架已经稳定：显式 Rendering、值语义状态、双后端一致的创建入口，这些是后面所有功能的地基，不需要再回头改形状。2026-12-21 的复核确认 CBV/SRV/UAV/Sampler 视图工厂已不再拖后腿；但"建得出描述符"离"shader 能读到"还差最关键的一段绑定接线——而 Vulkan 的堆 layout 与根签名 layout 还是两套体系，必须先在接口层面定案，不能等到绑定时再打补丁。

当前真正还在拖的是**"接口能表达、后端没做到"的那一段**——表绑定/堆绑定、根描述符、离屏 RTV/DSV、`TextureViewDesc`、纹理上传。它们不会让编译失败，只会让运行结果错，而且错得很安静（绑定调用是 no-op、句柄有效但无法挂到 Rendering、纹理里没有像素）。这一类问题优先级高于新功能：先把"能表达就必须做到，做不到就抛异常"这条落实，再往上堆 MSAA resolve、mipmap 生成、间接绘制、多交换链。

按现在的节奏，最近的一次闭环是 **描述符表绑定 + 离屏 RTV/DSV + 纹理上传/采样测试**；做完这三件，基础 3D 场景和贴图渲染才真正成立。