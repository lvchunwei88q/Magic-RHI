# Magic-RHI 接口调整方案（D3D12 / Vulkan 双后端）

> 基线：HEAD `b222ce1`，`VERSION` 0.18.2.2。
> 口径：**只写还没落地的调整方向与判据**。已经实现的不再记录，也不留"已落地/已验证"的痕迹——代码就是记录。

---

## 0. 核心结论

公共层的建模方向是对的：以 D3D12 语义为基准，Vulkan 翻译。剩下没闭合的摩擦点只有四处：

1. **根描述符在 Vulkan 上无法直接表达。** D3D12 根参数可以放一个 GPU 虚拟地址的 CBV/SRV/UAV，Vulkan 没有对应原语，VK 侧这六个入口仍是空的。
2. **表绑定带偏移在 Vulkan 上丢失。** `DescriptorHeap + offset` 的组合落到 VK 侧只剩一个写死的 `{Standard,0}`。
3. **纹理/采样器视图参数没进接口。** RTV/DSV/SRV/UAV 的格式、维度、mip、layer、aspect 都没有显式描述结构，后端只能猜。
4. **动态状态的边界只有口头约定。** PSO 静态状态与真正可动态改的状态没有在类型上分开，拓扑这类"能改但改错就崩"的项目前仍在两端写死。

这四条的共同点：**都是"接口看起来能表达，后端悄悄做不到"**。公共层只暴露两端都能兑现的能力，是这一层唯一的长期约束。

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
| 根 CBV/SRV/UAV | VK 侧六个入口空，`BufferVulKan::GetGPUVirtualAddress` 恒 0 | 三选一：每 root 参数一个 1-binding set；`VK_KHR_push_descriptors`；或统一降到 table + 32bit constants 并立约束 |
| 表绑定 + 偏移 | VK 写死 `{Standard,0}`，丢弃 `offsetInDescriptorsFromTableStart` | 按参数声明的堆类型定位，按 offset 取具体 binding |
| 纹理/采样器视图 | 无描述结构，句柄只占槽 | 引入 `TextureViewDesc`，RTV/DSV/SRV/UAV 都从它派生 |
| 采样器 | VK `CreateSamplerState` 返回 `nullptr` | 从 `SamplerStateDesc` 转 `VkSampler`；D3D12 侧纹理描述符也要回到 standard 堆 |
| 动态状态 | `RHIRasterizerState` 等三个空类已删，改为值语义描述结构 | 补"拓扑"这一项：PSO 记拓扑类型，命令列表只切同类型下的具体拓扑 |
| Rendering 附件格式 | `RHIRenderingDesc` 不带格式 | 带 `RenderTargetFormats[]` + `DepthStencilFormat`，用于与 PSO 比对 |

### 1.3 准入标准

新增/调整一个接口前，五问全部能答"是"才进公共层：

1. 两个后端都能用**同一套参数**实现，不需要后端私有分支？
2. 配错时能**抛异常并点名字段**，而不是静默降级或让驱动兜底？
3. 语义能在注释里用两句话说清，且不依赖"调用顺序正确"这种隐含契约？
4. 没有它就写不出主流渲染流程（不是"方便"，是"写不出来"）？
5. 落地后能被现有五个测试之一或新增用例覆盖？

答不上第 1 条 → 归到后端私有能力，不进公共层。答不上第 2 条 → 先补校验再谈接口。

---

## 2. Rendering 余项

显式 `BeginRendering` / `EndRendering` + `RHILoadOp` / `RHIStoreOp` 的骨架已经在位，剩下两条：

1. **`ClearRenderTargetView` / `ClearDepthStencilView` 语义不统一。** 前者两端行为一致，后者一个空体、一个 `// TODO`。要么统一成"Rendering 范围之外的独立清除命令"，要么明确写"只能通过 LoadOp::Clear 清"，删掉这两个入口。倾向前者：深度/模板的局部清除（比如只清模板位、保留 depth）在 scope 外做不了。
   注意 Vulkan 的限制——`vkCmdClearAttachments` 要求当前渲染实例的深度附件 `loadOp == LOAD`；如果 `BeginRendering` 用的是 `Clear`，清除命令会被静默忽略。这条必须写进注释，否则下一个人一定会踩。

2. **附件格式不在描述里，PSO 与 Rendering 无法比对。** `RHIRenderingDesc` 目前只有 view 指针，PSO 的 `RenderTargetFormats` / `DepthStencilFormat` 无从校验。加上格式后，`BeginRendering` 入口逐槽比对，不匹配直接抛异常并点名第几个附件。

配套：后缓冲作为渲染目标时 `LoadOp` 只能是 `Clear` / `DontCare`（`Load` 会让上一帧内容与当前 PSO/视图状态错位），这条校验已在 `IsSwapChainBackBuffer()` 上落。

---

## 3. View 描述：一个结构管四种视图

**未落地。** 目前 RTV/DSV/SRV/UAV 四个创建入口各自只收 `RHITexture*`，格式、维度、mip、layer、aspect 全靠后端默认推断，所以才会出现"DSV 只占槽不建描述符"这种半成品。

目标形状：

```cpp
enum class TextureViewType { Texture1D, Texture2D, Texture2DArray, Texture3D, TextureCube };

struct TextureViewDesc
{
    TextureViewType viewType   = TextureViewType::Texture2D;
    RHITextureFormat format    = RHITextureFormat::UNKNOWN; // UNKNOWN = 用资源自身格式
    uint32_t baseMipLevel      = 0;
    uint32_t mipLevelCount     = 1;
    uint32_t baseArrayLayer    = 0;
    uint32_t arrayLayerCount   = 1;
    RHIImageAspect aspect      = RHIImageAspect::Color;      // Color / Depth / Stencil / DepthStencil
};
```

原则：

- **格式显式**，不允许"用资源默认格式"这种隐式回退悄悄生效——`UNKNOWN` 时取资源格式，但要在 debug 下打日志；
- **aspect 由调用方说清**，D16/D32 的 SRV 到底读 depth 还是 depth+stencil，后端不能猜（Vulkan 侧才能正确填 `VkImageAspectFlags`，D3D12 侧才能选对 `D3D12_SRV_DIMENSION`）；
- 四个创建入口都收 `const TextureViewDesc&`，缺省值就是"整个资源、默认格式、单 mip 单 layer"，常见用法不多写一行；
- 校验集中一处：`viewType` 与资源 `dimension` 必须相容，`baseMip + count` 不越界，aspect 与格式必须相容（`D16_UNORM` 给 `Color` 直接抛）。

---

## 4. 绑定：Vulkan 侧的两处结构性缺口

**均未落地。**

### 4.1 表级绑定

`SetGraphicsRootDescriptorTable` / `SetComputeRootDescriptorTable` 要做的三件事：

1. 用参数声明的**堆类型**（不是常量 `Standard`）去取 `VkDescriptorSet`；
2. 用 `offsetInDescriptorsFromTableStart` 定位到具体 binding，而不是永远取第 0 个；
3. 校验 `layoutInfo` 的 binding 数量与请求的 range 是否匹配，不匹配抛异常。

### 4.2 根描述符

三选一，按代价排序：

| 方案 | 代价 | 适用 |
|---|---|---|
| 每 root 参数一个 1-binding set | 每次绑定一次 `vkUpdateDescriptorSets`，可接受 | 参数数量少、不追求极致 |
| `VK_KHR_push_descriptors` | 零分配、绑定即命令，需设备支持并在 pipeline layout 加 `PUSH_DESCRIPTOR` 位 | 推荐方向 |
| 统一降到 table + 32bit constants | 公共层最干净，但改变上层写法 | 想彻底统一语义时 |

无论选哪个，都要同时解决"buffer 拿不到 GPU 地址"——Vulkan 没有这个概念，返回值只能是 0 或误导性的句柄。短期先在公共头写清"Vulkan 后端不保证 GPU 虚拟地址有效"，避免上层拿它做算术。

---

## 5. PSO 静态状态与动态状态的边界

固定功能状态已经是值语义：`RHIDefinitions.h` 里放描述结构，PSO 创建时逐字段转成 `D3D12_*_DESC` / `VkPipeline*StateCreateInfo`，非法组合在 `ValidateDepthStencilState` 一类校验里直接抛异常并点名字段。这条路线保留。

### 5.1 判据

一个状态该进 PSO 还是该留命令列表，只看一条：**改它会触发管线重编译吗？**

- 会 → PSO 静态状态（rasterizer、blend、depthStencil、拓扑类型、RT 格式）；
- 不会 → 动态状态（viewport、scissor、stencil ref、blend factor、同拓扑类型下的具体拓扑）。

### 5.2 余项

- **拓扑**：类型（point/line/triangle/patch）进 PSO，具体拓扑（list/strip）进命令列表。目前两端 PSO 都写死 `TRIANGLE` / `TRIANGLE_LIST`，类型这一半还没进描述；
- **索引缓冲**：`IASetIndexBuffer` 在 VK 侧还是空函数，`DrawIndexed` 因此不可用；
- 动态状态不提供"查询当前值"的接口——查询会鼓励"先读再改"的写法，两端都要额外镜像状态。

---

## 6. Barrier

保留 `RHIResourceState` 的 D3D12 语义命名（`PRESENT` / `RENDER_TARGET` / `DEPTH_WRITE` / `DEPTH_READ` / `PIXEL_SHADER_RESOURCE` / `COPY_SOURCE` / `COPY_DEST` …）。Vulkan 侧的翻译已经集中到 `Internal/VulkanStateConversion.h`（`ConvertToVkImageLayout` / `ConvertToVkAccessFlags` / `ConvertToVkPipelineStageFlags` / `GetImageAspectMask`），任何新状态只在这一个文件里加映射。

还要处理的两点：

1. **aspect 从哪来。** barrier 目前不区分 image 的 aspect，靠"资源创建时是深度格式就当深度"的隐式规则。视图引入 `TextureViewDesc` 后，aspect 由视图说清，barrier 侧才能正确填 `VkImageSubresourceRange`；
2. **subresource 粒度。** 现在整资源一把转，mip 级并行写入（比如生成 mipmap 链）需要按 mip/layer 转。这个能力属于"暂时够用、长期要补"，等 mipmap 生成落地时一起做。

不做的事：自动推导资源状态、隐式插入 barrier、按访问记录做状态跟踪。谁用资源谁声明状态，声明错了就报错。

---

## 7. 资源描述 / Map / 生命周期

**均未落地。**

1. **`BufferDesc` / `TextureDesc` 全程 `const`。** 现在 `CreateBuffer(BufferDesc&)` 非 const，后端借机就地改写调用方对象（对齐后把 `SizeInBytes` 改大），既让调用方 desc 被静默改掉，也没法传临时对象。改成 `const BufferDesc&`，对齐只影响内部创建尺寸；
2. **`InitialState`。** 资源创建时带上初始状态，避免"建完先猜它在什么状态"。没给就用最保守的默认（`COMMON` / `GENERAL`），并在 debug 下提示"首次使用时需要显式 barrier"；
3. **Map 范围。** `Map` / `Unmap` 要带实际读写范围：Readback 声明读取范围、Upload 声明写入范围。声明为零长度时按"整段"处理，但要在注释里写明这是便捷路径而非默认语义；
4. **生命周期。** 资源销毁要能等 GPU：`DestroyResource` 至少在 debug 下检查引用计数与在飞帧，避免"销毁了但命令还在跑"。这条同时约束后端内部——`CreateBuffer` 里同步等 GPU、关闭顺序先 reset 堆后 `waitIdle`，都属于这一类问题。

---

## 8. 实施顺序

只看未完成的里程碑。

| 里程碑 | 内容 | 判据 |
|---|---|---|
| M2 余项 | 拓扑类型进 PSO、索引缓冲两端、深度链路（真 RTV/DSV + Clear + 格式校验） | 能画索引网格、能画带深度测试的场景 |
| M3 | `TextureViewDesc` + 四类视图真建 + 采样器 | 纹理能被采样、能当 UAV 写，双后端一致 |
| M4 余项 | Vulkan 表绑定修正 + 根描述符方案定案 | 一个 PSO 带两个表（第二个带偏移）能绑对 |
| M5 | 子资源 barrier、Map 范围、`InitialState`、`const` 描述 | 上传/回读/子资源语义一致，ASan 无越界 |
| M6 | 多帧 fence、描述符池回收、关闭顺序、sub-allocation、多交换链 | 敢放进长时间运行的程序 |

M2 的深度链路是当前唯一阻塞项：视图不真建，Clear 写了也没处用；格式不进 `RHIRenderingDesc`，PSO 与附件永远对不上。

---

## 9. 待验收

只列尚未满足的。

- [ ] `TextureViewDesc` 落地后，D16/D32 纹理的 SRV aspect 由调用方指定，两后端一致
- [ ] PSO 附件格式与 `RHIRenderingDesc` 不匹配时抛异常并点名第几个附件
- [ ] VK 侧 `ClearDepthStencilView` 在 `loadOp == LOAD` 前提下生效，`Clear` 前提下给出明确错误而非静默忽略
- [ ] 一个 PSO 带两个 descriptor table（第二个带非零偏移），两后端采样结果一致
- [ ] 根描述符方案定案后，`GetGPUVirtualAddress` 的返回值语义在公共头写清
- [ ] `BufferDesc` / `TextureDesc` 全程 `const`，能传临时对象
- [ ] `Map` / `Unmap` 的实际范围能被驱动看到（D3D12 侧 Upload `Unmap` 现在报零字节）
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

公共层的骨架已经稳定：显式 Rendering、值语义状态、双后端一致的创建入口，这些是后面所有功能的地基，不需要再回头改形状。

真正还在拖的是**"接口能表达、后端没做到"的那一段**——根描述符、表偏移、视图描述、深度视图。它们不会让编译失败，只会让运行结果错，而且错得很安静（句柄有效但内容为空、绑定成功但资源不对）。这一类问题优先级高于新功能：先把"能表达就必须做到，做不到就抛异常"这条落实，再往上堆 RTV/DSV、纹理上传、多交换链。

按现在的节奏，深度链路（视图 + Clear + 拓扑 + 格式校验）是最近的一次闭环，做完 3D 场景才真正成立。