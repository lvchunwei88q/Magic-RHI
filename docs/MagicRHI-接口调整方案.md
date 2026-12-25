# Magic-RHI 接口调整方案（D3D12 / Vulkan 双后端）

> 基线：HEAD `e82c7bb`，`VERSION` 0.31.4.2（2026-12-25 复核）。
> 口径：**只写还没落地的调整方向与判据**。已经实现的不再展开，代码就是记录；只在需要说明缺口时点到已落地的部分。

---

## 0. 核心结论

公共层的建模方向不变：以 D3D12 语义为基准，Vulkan 翻译。

离屏 RTV/DSV、`TextureViewDesc`、PSO 附件格式校验已落地。12-25 复核后，尚未闭合的摩擦点收敛为四处：

1. **纹理上传通路缺失。** `TextureDesc` 没有 `InitialData`，`RHICommandList` 没有 `CopyBufferToTexture` / `CopyTextureToBuffer`；`CreateTexture` 不能写入 CPU 像素。D3D12 `CopyResource` 仍只按 buffer 处理，Vulkan 虽有 Buffer↔Texture 分支但只覆盖整图/mip0/单层且依赖调用方手动转布局，不适合直接当公共上传接口。
2. **描述符绑定还没有统一落点。** D3D12/Vulkan 的 `Set*RootDescriptorTable` 都是空实现，D3D12 `SetDescriptorHeaps` 也是空实现；Vulkan 的 `DescriptorHeapVulkan` 自建了一套按配额类型排 binding 的 `VkDescriptorSetLayout`，而 `RHIRootSignatureVulkan` 又按每个 `DescriptorTable` 建了一套 layout，二者尚未统一。根描述符在 Vulkan 上仍无实现（六个入口为 `TODO`）。
3. **纹理视图仍有边界项。** `TextureViewDesc` 已覆盖 format/mip/layer/aspect 并用于 SRV/UAV/RTV/DSV；剩余 texel buffer（`Format` / typed buffer / `VkBufferView`）以及 1D/Cube 资源与视图类型。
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
| 描述符堆与根签名的绑定关系 | 两端 `Set*RootDescriptorTable` 与 D3D12 `SetDescriptorHeaps` 都是空实现；Vulkan 堆 layout 与根签名 per-table layout 两套未统一 | 先定 layout 归属与映射，再补两端绑定；`RHIDescriptorSlot` 的 `Type/Index` 必须能定位到表内 GPU handle / `vkCmdBindDescriptorSets` 的 set 与 binding+offset |
| 根 CBV/SRV/UAV | Vulkan 六个入口仍是 `TODO`，`BufferVulkan::GetGPUVirtualAddress` 恒 0 | 三选一：每 root 参数一个 1-binding set；`VK_KHR_push_descriptors`；或统一降到 table + 32bit constants 并立约束（短期推荐） |
| 纹理上传 | `CreateTexture` 只能创建资源；`RHICommandList` 无 Buffer↔Texture 拷贝入口 | 补 `CopyBufferToTexture` / `CopyTextureToBuffer`、共享 footprint/RowPitch/SlicePitch 计算与 `TestTextureUpload` 读回；便捷 `UploadTexture` 后续再加（见 7.1） |
| 纹理视图剩余项 | `TextureViewDesc` 已用于 SRV/UAV/RTV/DSV；texel buffer 配额仍被工厂拒绝；1D/Cube 资源未支持 | SRV/UAV 描述补齐 texel buffer 的 Format 与 D3D12 typed buffer / Vulkan `VkBufferView`，或先收掉 texel 配额；1D/Cube 视资源扩展再补 |
| 动态状态 / PSO | 命令级拓扑已可用；PSO 拓扑类型与 MSAA sample count 仍写死，Vulkan 缺 tessellation state | 拓扑类型（point/line/triangle/patch）和 sample count 进 PSO 描述；PATCH 配 `VkPipelineTessellationStateCreateInfo` |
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

显式 `BeginRendering` / `EndRendering` + `RHILoadOp` / `RHIStoreOp` 的骨架和附件格式校验已经闭环：

1. **附件格式走视图，不在 `RHIRenderingDesc` 里重复填。** 公共 `RHIRenderTargetView / RHIDepthStencilView` 暴露 `GetFormat()`；`BeginRendering` 记录绑定视图的格式，图形 PSO 在创建时缓存 `RenderTargetFormats / DepthStencilFormat`，`SetPipelineState(Graphics)` 在渲染范围内逐槽比对，不匹配抛异常并点名字段。图形 PSO 只允许在 `BeginRendering` / `EndRendering` 之间绑定。
2. **离屏 RTV/DSV 已可用。** `Device::CreateRenderTargetView / CreateDepthStencilView` 接收 `TextureViewDesc`，两端实现并保存格式/aspect；D3D12 使用可增长的 RTV/DSV 描述符池，Vulkan 创建对应 `VkImageView`。
3. **全区域清屏已修正。** D3D12 `BeginRendering` 全区域 clear 向 `ClearRenderTargetView / ClearDepthStencilView` 传 `0, nullptr`，让驱动/调试层识别为完整子资源初始化；局部 `RenderArea` 仍传 `1, &rect`。

仍余：MSAA sample count 与多 viewport（归到第 5 节 PSO 静态状态），以及 MRT / 深度读回类测试用例。当前 `TestOffscreenRender` 覆盖 RGBA8 颜色 + D32_FLOAT 深度、RTV/DSV、PSO、`BeginRendering` Clear/显式 Clear、`DrawIndexed(3)`，尚无像素读回断言。

---

## 3. 视图描述

### 3.1 已落地的部分（不再展开）

- `RHIDescriptorView.h` 定义 `TextureViewDesc`：`ViewType`（2D/2DArray/2DMS/2DMSArray/3D）、`Format`、`BaseMipLevel / MipLevelCount`、`BaseArrayLayer / ArrayLayerCount`、`Aspect`。
- `ResolveTextureViewDesc` 统一校验并解析零值范围（"0 = 全部剩余"），SRV/UAV/RTV/DSV 共用；`RHIImageAspect` 收敛为 `Color / Depth / DepthStencil`。
- `RHIDescriptorHeap` 的 CBV/SRV/UAV/Sampler 工厂已落地，texture SRV/UAV 按视图描述取 mip/layer/format；D16/D32 的 SRV aspect 由调用方指定并在两端一致校验。
- `Device::CreateRenderTargetView / CreateDepthStencilView` 接收 `TextureViewDesc`；D3D12 写到独立的可增长 RTV/DSV 描述符池，Vulkan 建 `VkImageView`；attachment view 保存格式/aspect 供 PSO 附件校验。
- 两端已对齐的基本规则：CBV 256 字节对齐/大小约束；raw buffer 4 字节对齐且 D3D12 按 DWORD 计 `FirstElement/NumElements`、格式 `DXGI_FORMAT_R32_TYPELESS`；structured buffer offset/size 按 stride 对齐；Vulkan buffer offset 额外检查 `minUniformBufferOffsetAlignment / minStorageBufferOffsetAlignment`。
- 当前固定语义：buffer 只支持 raw / structured；texture SRV/UAV 的 mip/layer/format/aspect 由 `TextureViewDesc` 描述；UAV 受 D3D12 限制仍只支持单 mip。

### 3.2 仍未落地的部分

- **texel buffer**：`UniformTexelBuffer / StorageTexelBuffer` 配额仍可分配，但 `ShaderResourceViewDesc / UnorderedAccessViewDesc` 没有 texel `Format` 表达，D3D12/Vulkan 工厂遇到 texel 槽位直接拒绝。要么补 Format + D3D12 typed buffer / Vulkan `VkBufferView`，要么从公共配额枚举里拿掉。
- **1D/Cube**：当前 `TextureViewType` 只暴露纹理创建路径能产生的 2D/2DArray/2DMS/2DMSArray/3D；1D 纹理与 Cube view 尚未支持，等纹理创建维度扩展后再补。
- **更细的视图格式覆盖**：当前 `RHIImageAspect` 只有 `Color / Depth / DepthStencil`，没有单独的 `Stencil`；如果以后需要只读 stencil 的 SRV/DSV，再单独扩展并同步 barrier 的 aspect 映射。

---

## 4. 绑定：两端都要补的连线

**均未落地。**

### 4.1 表级绑定与堆绑定

两端命令列表的 `SetGraphicsRootDescriptorTable` / `SetComputeRootDescriptorTable` 目前是空函数体；D3D12 的 `SetDescriptorHeaps` 也是空函数体。需要做的三件事：

1. **D3D12**：把 `RHIDescriptorHeap` 背后的 native resource heap / sampler heap 通过 `ID3D12GraphicsCommandList::SetDescriptorHeaps` 绑定（去重、按类型拆分）；表绑定时按 `RHIDescriptorSlot` 的 `Type` 与 `offsetInDescriptorsFromTableStart` 计算起始槽位，用 `GetGPUHandle` 得到 `D3D12_GPU_DESCRIPTOR_HANDLE` 并调用 `SetGraphicsRootDescriptorTable / SetComputeRootDescriptorTable`；
2. **Vulkan**：先解决 `DescriptorHeapVulkan` 与 `RHIRootSignatureVulkan` 的 layout 统一。两种可行方向：
   - **方向 A（推荐，改动小）**：根签名不再为每个 `DescriptorTable` 自建 layout，而是从 `DescriptorHeapVulkan` 的全局 set layout 派生/复用（`DescriptorTable` 只声明它使用哪一段 binding + 参数可见性），绑定时用 `vkCmdBindDescriptorSets` 绑定堆的全局 `VkDescriptorSet` 并按 table 偏移映射 set 内的 binding；
   - **方向 B**：保留根签名 per-table layout，让描述符堆按根签名的 layout 分配 set/写入描述符，`RHIDescriptorSlot` 增加 set/binding 映射。代价是描述符堆需要知道自己被哪些 PSO/根签名使用，分配生命周期更复杂。
3. **两端都要校验** `offsetInDescriptorsFromTableStart` 不越界、表参数类型与槽位类型匹配；不匹配抛异常并点名字段。

### 4.2 根描述符

三选一，按代价排序：

| 方案 | 代价 | 适用 |
|---|---|---|
| 每 root 参数一个 1-binding set | 每次绑定一次 `vkUpdateDescriptorSets`，可接受 | 参数数量少、不追求极致 |
| `VK_KHR_push_descriptors` | 零分配、绑定即命令，需设备支持并在 pipeline layout 加 `PUSH_DESCRIPTOR` 位 | 推荐方向（长期） |
| 统一降到 table + 32bit constants | 公共层最干净，但改变上层写法 | 想彻底统一语义时（短期推荐先立约束） |

无论选哪个，都要同时解决"buffer 拿不到 GPU 地址"——Vulkan 没有这个概念，`BufferVulkan::GetGPUVirtualAddress` 返回 0。短期先在公共头写清"Vulkan 后端不保证 GPU 虚拟地址有效"，避免上层拿它做算术。

---

## 5. PSO 静态状态与动态状态的边界

固定功能状态已经是值语义：`RHIDefinitions.h` 里放描述结构，PSO 创建时逐字段转成 `D3D12_*_DESC` / `VkPipeline*StateCreateInfo`，非法组合在 `ValidateDepthStencilState` 一类校验里直接抛异常并点名字段。这条路线保留。

### 5.1 判据

一个状态该进 PSO 还是该留命令列表，只看一条：**改它会触发管线重编译吗？**

- 会 → PSO 静态状态（rasterizer、blend、depthStencil、拓扑类型、RT 格式、sample count）；
- 不会 → 动态状态（viewport、scissor、stencil ref、blend factor、同拓扑类型下的具体拓扑）。

### 5.2 余项

- **拓扑**：类型（point/line/triangle/patch）进 PSO，具体拓扑（list/strip）进命令列表。目前两端 PSO 仍写死 `TRIANGLE` / `TRIANGLE_LIST`（D3D12 `psoDesc.PrimitiveTopologyType`、Vulkan `InputAssemblyState.topology`）；命令级 `IASetPrimitiveTopology` 已可用，但 PSO 校验层会在两者不一致时报错。
- **MSAA**：`GraphicsPipelineStateDesc` 没有 sample count，D3D12 `SampleDesc.Count` 和 Vulkan `multisampleState.rasterizationSamples` 都写死 1；需要把 sample count 加进 PSO 描述，并与附件 sample count 校验。
- **Tessellation**：Vulkan 图形管线接受 HS/DS stage，但没有创建 `VkPipelineTessellationStateCreateInfo`（`patchControlPoints`），PATCH 拓扑和细分管线无法合法创建。
- **多 viewport**：Vulkan 当前 `viewportCount = 1`，需要切到 `VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT_EXT / SCISSOR_WITH_COUNT_EXT` 才能支持多视口。
- **索引缓冲**：两端已可用，绑定入口不带 `nullptr` 解绑语义（Vulkan 表达不了），`offset` 必须按索引宽度对齐。
- 动态状态不提供"查询当前值"的接口——查询会鼓励"先读再改"的写法，两端都要额外镜像状态。

---

## 6. Barrier

保留 `RHIResourceState` 的 D3D12 语义命名（`PRESENT` / `RENDER_TARGET` / `DEPTH_WRITE` / `DEPTH_READ` / `PIXEL_SHADER_RESOURCE` / `COPY_SOURCE` / `COPY_DEST` …）。Vulkan 侧的翻译已经集中到 `Internal/VulkanStateConversion.h`（`ConvertToVkImageLayout` / `ConvertToVkAccessFlags` / `ConvertToVkPipelineStageFlags` / `GetImageAspectMask`），任何新状态只在这一个文件里加映射。

`RHIResourceState::Undefined` 已按这条约定加入（layout→`VK_IMAGE_LAYOUT_UNDEFINED`、access→0、stage→`TOP_OF_PIPE`，D3D12 映射为 `COMMON`），用于"内容可丢弃"的路径。交换链 acquire 之后不再预录 transition 命令缓冲，后缓冲第一次使用时由调用方声明从 `Undefined` 出发。`TextureDesc::InitialState` 也已落地：D3D12 按它设置资源初始状态并校验 Usage，Vulkan 创建图像后设置初始布局；注意当前 Vulkan 创建路径会把初始布局直接转到目标布局，纹理上传流程先用 `Common` 或 `CopyDest`，不要用 `Undefined`。

还要处理的两点：

1. **barrier 的 aspect 仍不随视图走。** `TextureViewDesc` 已经能描述 aspect，但 barrier 目前仍靠"资源创建时是深度格式就当深度"的隐式规则，尚未把视图 aspect 传进 `VkImageSubresourceRange`；做只读 depth/stencil 分离视图前要补。
2. **subresource 粒度。** 现在整资源一把转，mip 级并行写入（比如生成 mipmap 链）和上传单个 mip 需要按 mip/layer 转。纹理上传第一版先要求调用方整资源转 `CopyDest` / 从 `CopyDest` 转出；按 mip/layer 的 barrier 与 mipmap 生成一起做。

不做的事：自动推导资源状态、隐式插入 barrier、按访问记录做状态跟踪。谁用资源谁声明状态，声明错了就报错。

---

## 7. 资源描述 / Map / 生命周期

**部分未落地。**

1. **`BufferDesc` 全程 `const`。** `Device::CreateBuffer(BufferDesc& desc, ...)` 仍是非 const，后端借机就地改写调用方对象（对齐后把 `SizeInBytes` 改大），既让调用方 desc 被静默改掉，也没法传临时对象；还导致 `InitialData` 按放大后的尺寸拷贝而越界读（问题清单 P1-9）。改成 `const BufferDesc&`，对齐只影响内部创建尺寸。`CreateTexture(const TextureDesc&, ...)` 已是 const。
2. **`InitialState`。** `TextureDesc::InitialState` 已落地并有校验；`BufferDesc` 仍不带初始状态（缓冲走默认状态/由内存类型决定），若后续需要"建完即可用的 CPU buffer"语义再考虑补，不急着扩接口。
3. **Map 范围。** `Map()` / `Unmap()` 仍不带实际读写范围：Readback 在 `Map` 里声明读取范围，Upload 的 `Unmap` 报零字节写入（D3D12 `BufferD3D12::Unmap` 固定 `D3D12_RANGE(0, 0)`）。需要让调用方声明读取/写入范围；声明为零长度时按"整段"处理，但要在注释里写明这是便捷路径而非默认语义。
4. **生命周期。** 资源销毁要能等 GPU：至少 debug 下检查引用计数与在飞帧，避免"销毁了但命令还在跑"。同时约束后端内部：`CreateBuffer` 带 `InitialData` 时同步 `WaitForGPU`、`Shutdown` 先 reset 堆/队列再等待 GPU，都属于这一类问题（见问题清单 P2-4 / P2-10 / P2-11）。

### 7.1 纹理上传通路（未落地，下一步）

**不是所有纹理都需要上传**：只有初始内容来自 CPU（文件解码、程序化生成、流式更新）的纹理才走上传；RTV/DSV、UAV、GPU 间复制得到的纹理由 clear/draw/compute/copy 写入。`CreateTexture` 只分配显存，不负责写入像素；`InitialState` 只决定布局/状态，不代表内容已初始化。

**接口形状（公共 `RHICommandList.h`）：**

```cpp
struct RHITextureCopyDesc
{
    uint32_t MipLevel = 0;
    uint32_t BaseArrayLayer = 0;
    uint32_t LayerCount = 1;

    uint32_t X = 0, Y = 0, Z = 0;
    uint32_t Width = 0, Height = 0, Depth = 0; // 0 = 取该 mip 的完整范围

    uint64_t BufferOffset = 0; // 字节
    uint32_t RowPitch = 0;     // 每行字节数
    uint32_t SlicePitch = 0;   // 每个深度/数组切片的字节数
};

virtual void CopyBufferToTexture(RHITexture* pDstTexture, RHIBuffer* pSrcBuffer,
                                 const RHITextureCopyDesc& desc) = 0;
virtual void CopyTextureToBuffer(RHIBuffer* pDstBuffer, RHITexture* pSrcTexture,
                                 const RHITextureCopyDesc& desc) = 0;
```

另提供公共 footprint 计算函数，统一计算行字节数、`RowPitch`（D3D12 要求 256 字节对齐）、`SlicePitch`、总大小与 `BufferOffset`（D3D12 要求 512 字节对齐）；调用方、D3D12 与 Vulkan 共用同一套布局，避免两端 pitch 解释不一致。

**契约：**

- 上传目标创建时带 `TextureUsage::CopyDest`，读回源带 `TextureUsage::CopySource`；两个后端都在拷贝入口校验 Usage（D3D12 本身不强制 Usage flag，不校验会与 Vulkan 行为不一致）。
- 拷贝在 `BeginRendering` / `EndRendering` 之外调用；barrier 保持显式：`Common -> CopyDest` → copy → `CopyDest -> CopySource / PixelShaderResource`。
- 第一版只支持未压缩颜色格式、单 mip / 单层子资源范围；压缩格式按 block 计算和深度 aspect 后续再扩。
- Vulkan 纹理目前是 `VK_SHARING_MODE_EXCLUSIVE`，拷贝队列与图形队列是不同 family；第一版要求纹理上传/读回只在 graphics command list 上录，独立 copy queue 需要后续补 queue family ownership release/acquire。

**后端实现：**

- D3D12：`ID3D12GraphicsCommandList::CopyTextureRegion`；纹理作为 `D3D12_TEXTURE_COPY_LOCATION::SUBRESOURCE`（`SubresourceIndex = MipLevel + BaseArrayLayer * mipLevels`），buffer 作为 `PLACED_FOOTPRINT`（`Offset / Footprint.Format / Width / Height / Depth / RowPitch / SlicePitch`），box 取公共 desc 的 `X/Y/Z/Width/Height/Depth`；读回反向。校验 RowPitch 256 对齐、Offset 512 对齐和 buffer 大小。
- Vulkan：构造 `VkBufferImageCopy` 调 `vkCmdCopyBufferToImage` / `vkCmdCopyImageToBuffer`。`bufferOffset` 是字节，`bufferRowLength` 是 **texel 数**（不是字节），`bufferImageHeight` 是行数（通常 `SlicePitch / RowPitch`）；`imageSubresource` 填 `aspectMask / mipLevel / baseArrayLayer / layerCount`；`imageOffset / imageExtent` 对应公共 desc。调用前假定纹理已由调用方 barrier 到 `TRANSFER_DST_OPTIMAL` / `TRANSFER_SRC_OPTIMAL`。
- 不复用现有 `CopyResource` 的纹理分支：D3D12 `CopyResource` 只按 buffer 处理且无类型校验；Vulkan 分支只覆盖整图/mip0/单层且假设调用方已转布局。后续再把 `CopyResource` 的纹理场景转发到新实现，并补 D3D12 类型校验（P1-14）。

**测试：`TestTextureUpload`**

1. 创建 4×4 `R8G8B8A8_UNORM` 纹理：`Usage = ShaderResource | CopyDest | CopySource`，`InitialState = Common`。
2. 创建 Upload buffer 写入已知 RGBA 图案；按共享 footprint 创建 Readback buffer。
3. graphics command list 录：`Common -> CopyDest` barrier → `CopyBufferToTexture` → `CopyDest -> CopySource` barrier → `CopyTextureToBuffer` → `CopySource -> PixelShaderResource` barrier。
4. 提交、`WaitForGPU`、`EndFrame`；Map readback，按行跳过 `RowPitch` padding，逐像素与源数据比对。
5. D3D12 / Vulkan 双后端，Debug / Release、Windows / Linux 都跑；后续再加缺失 Usage、pitch/buffer 过小、渲染范围内调用、压缩/深度格式拒绝等负向用例。

**便捷层（第二期）：** `UploadTexture(RHITexture*, const void*, uint64_t, const RHITextureCopyDesc&)`：计算 footprint → 建临时 Upload buffer → 在 graphics queue 录 barrier + copy → 提交等待 → 释放 staging；第一版同步等待即可，运行时大批量加载再换持久化 staging ring + 帧内提交。

---

## 8. 实施顺序

只看未完成的里程碑。

| 里程碑 | 内容 | 判据 |
|---|---|---|
| M2 余项 | 离屏 RTV/DSV、PSO 附件格式校验已完成；余拓扑类型/MSAA/tessellation 进 PSO | 点/线/patch/MSAA 管线通过两端校验层 |
| M3 余项 | CBV/SRV/UAV/Sampler 工厂、`TextureViewDesc`、离屏 RTV/DSV 已完成；余纹理上传（`CopyBufferToTexture` / `CopyTextureToBuffer` + footprint + staging）、`TestTextureUpload` 读回、采样闭环、texel buffer | 贴图能上传、读回一致并被采样，能当 UAV 写，两端逐像素一致 |
| M4 | 两端描述符表绑定接线：先定 Vulkan 堆 layout 与根签名 layout 的方案，再补 `Set*RootDescriptorTable` / `SetDescriptorHeaps`；根描述符方案定案 | 一个 PSO 带两个表（第二个带非零偏移）能绑对，Vulkan 无 layout 校验错误 |
| M5 | 子资源 barrier、Map 范围、`BufferDesc` const 化；`TextureDesc::InitialState` 已完成 | 上传/回读/子资源语义一致，ASan 无越界 |
| M6 | 描述符堆/池生命周期、关闭顺序、多交换链、Present 自愈（VMA/D3D12MA 分配与多帧 fence 已完成：Vulkan `MAX_FRAMES_IN_FLIGHT = 2`，信号量与 fence 已按帧/按图拆开） | 敢放进长时间运行的程序 |

当前第一顺位是 **M3 余项的纹理上传底层 + `TestTextureUpload` 读回**，之后接 **M4 的描述符绑定接线** 与 **纹理采样闭环**；描述符绑定决定已落地的描述符能否上 GPU，纹理上传决定贴图是否有真实像素，两者合起来才能跑通完整的贴图渲染链路。

---

## 9. 待验收

只列尚未满足的。

- [ ] `CopyBufferToTexture` / `CopyTextureToBuffer` 落地，4×4 RGBA8 纹理经上传再读回与源数据逐像素一致（D3D12/Vulkan，含 RowPitch padding）
- [ ] `TestOffscreenRender` 通过纹理读回增加像素断言（依赖 `CopyTextureToBuffer`）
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

公共层的骨架已经稳定：显式 Rendering、值语义状态、双后端一致的创建入口，这些是后面所有功能的地基，不需要再回头改形状。2026-12-25 的复核确认 `TextureViewDesc`、离屏 RTV/DSV、PSO 附件格式校验已经闭环，不再拖后腿；但"建得出描述符"离"shader 能读到"还差最关键的一段绑定接线——Vulkan 的堆 layout 与根签名 layout 还是两套体系，必须先定案。

当前真正还在拖的是**"接口能表达、后端没做到"的那一段**——纹理上传、表绑定/堆绑定、根描述符、texel buffer、PSO 静态状态。它们不会让编译失败，只会让运行结果错，而且错得很安静（绑定调用是 no-op、纹理里没有像素）。这一类问题优先级高于新功能：先把"能表达就必须做到，做不到就抛异常"这条落实，再往上堆 MSAA resolve、mipmap 生成、间接绘制、多交换链。

按现在的节奏，最近的一次闭环是 **纹理上传/读回 + 描述符表绑定 + 纹理采样测试**；做完这三件，基础 3D 场景和贴图渲染才真正成立。