# MagicRHI 剩余工作清单（按代码量估）

> 2026-12-08 初版；**2026-12-11 逐条复核**；**2026-12-14 二次复核**（对照 `4849646`）；**2026-12-21 三次复核**（对照 `4fc34e9`）；**2026-12-25 四次复核**（对照 HEAD `e82c7bb`，`VERSION` 0.31.4.2，离屏 RTV/DSV 与 PSO 附件格式校验已落地，新增 `TestOffscreenRender`）。
> 目标口径：RTV/DSV 与深度、模板缓冲可用，贴图可创建并上传，多交换链可建可销，基本渲染 + 常用高级功能齐备。
> 估算方式：双后端源码 + 测试的有效行数（`.h/.cpp/.hpp`，不含 `d3dx12.h`），误差约 ±25%，不含文档。

## 一句话结论

有效源码约 **18,914 行**（不含 `d3dx12.h`；含约 **22,208 行**）。按代码量估完成度约 **87%**，按功能可用性约 **65%**。剩余工作量约 **3,300 行**，主要集中在**纹理上传**、**描述符表绑定**以及后续 PSO/高级特性与工程正确性。

离屏 RTV/DSV、PSO 附件格式校验和离屏渲染测试已经闭环；现在最卡的是两件事：**纹理上传通路**、**描述符绑定（表绑定 / 堆绑定 / 根描述符）**。纹理上传做完并接到描述符绑定后，才能形成"上传贴图 → SRV/Sampler → shader 采样"的完整链路。

## 现状基数（实测，2026-12-25）

| 模块 | 文件数 | 有效行数 |
| --- | --- | --- |
| `Engine/Source/Runtime/RHI` | 37 | 5,083 |
| `Engine/Source/Runtime/D3D12RHI` | 33 | 4,847 |
| `Engine/Source/Runtime/VulkanRHI` | 33 | 6,573 |
| `Tests`（`.cpp/.h/.hpp`，不含 HLSL） | 11 | 2,411 |
| **合计** | **114** | **18,914** |

- 口径：只统计 `.h/.cpp/.hpp`；`D3D12RHI` 排除了第三方 `Internal/d3dx12.h`。
- 与 12-21 基线（106 文件 / 17,413 行）相比净增约 1,501 行，增量来自 `TextureViewDesc` 落地、双后端离屏 RTV/DSV、D3D12 附件描述符池、PSO 附件格式校验与 `TestOffscreenRender`。

## 12-21 → 12-25 落地的关键改动

- **`TextureViewDesc` 与视图范围落地**：
  - 公共 `TextureViewDesc` 支持 `ViewType`（2D/2DArray/2DMS/2DMSArray/3D）、`Format`、mip/layer 范围、`Aspect`；
  - 新增 `ResolveTextureViewDesc` 统一校验并解析零值范围；`RHIImageAspect` 收敛为 `Color / Depth / DepthStencil`；
  - texture SRV/UAV 按视图描述取 mip/layer/format；`TestResourceDescriptorRootSig` 覆盖视图格式与 aspect 校验。
- **离屏 RTV/DSV 落地**：
  - 公共 `Device::CreateRenderTargetView / CreateDepthStencilView` 接 `TextureViewDesc`；
  - 两端实现视图创建并保存格式/aspect；D3D12 使用可增长的独立 RTV/DSV 描述符池，Vulkan 创建对应 `VkImageView`；
  - 新增 `TestOffscreenRender`（128×128 RGBA8 + D32_FLOAT，RTV/DSV + PSO + `BeginRendering` Clear/显式 Clear + `DrawIndexed(3)`）。
- **PSO 附件格式校验闭环**：
  - `GraphicsPipelineStateDesc` 带 `RenderTargetFormats / DepthStencilFormat`，PSO 创建时校验并缓存格式；
  - `BeginRendering` 记录绑定视图的格式；图形 PSO 必须在渲染范围内绑定，绑定时与当前附件格式逐槽比对，不匹配抛异常并点名字段；
  - `TestResourceDescriptorRootSig` 覆盖创建期格式校验、绑定期不匹配拒绝、渲染范围外禁止绑定图形 PSO。
- **D3D12 全区域清屏修复**：
  - `BeginRendering` 全区域 clear 向 `ClearRenderTargetView / ClearDepthStencilView` 传 `0, nullptr`，让驱动/调试层识别为完整子资源初始化；局部 `RenderArea` 仍传 `1, &rect`（`46cf977`）。
- **测试与配置**：
  - `TestOffscreenRender` 加入 CMake 与 `.vscode/launch.json`；
  - 2026-12-24/25 在 Windows 与 WSL/Linux 的 Debug/Release 全量重编并运行全部测试通过；`TestOffscreenRender` 目前尚无数值读回断言，待纹理读回接口补齐。

## 仍未打通的关键点

1. **纹理上传通路缺失。** `TextureDesc` 没有 `InitialData`，`RHICommandList` 没有 `CopyBufferToTexture` / `CopyTextureToBuffer`；`CreateTexture` 只能创建资源，不能写入 CPU 像素。D3D12 `CopyResource` 仍只按 buffer 处理；Vulkan 虽已有 Buffer↔Texture 拷贝分支，但只覆盖整图/mip0/单层且依赖调用方手动转布局，不能作为公共上传接口。
2. **描述符绑定尚未接线。** `CommandListD3D12::SetDescriptorHeaps`、两端的 `SetGraphicsRootDescriptorTable / SetComputeRootDescriptorTable` 都是空实现；Vulkan 的六个 `Set*Root{ConstantBuffer,ShaderResource,UnorderedAccess}View` 仍是 `TODO`。描述符建出来了，但还不能通过根签名绑到 shader。
3. **Vulkan 存在两套 descriptor set layout。** `DescriptorHeapVulkan` 自建一套按配额类型顺序分配 binding 的 layout 和全局 set；`RHIRootSignatureVulkan` 又按每个 `DescriptorTable` 参数建立一套 layout 并交给 pipeline layout。二者尚未统一，表绑定接线时需要先定映射方案。
4. **PSO 收尾与高级特性未做。** PSO 拓扑类型在两端仍写死三角形、采样数写死 1、Vulkan 没有 tessellation state；MSAA resolve、mipmap 生成、间接绘制、多交换链都还没有。
5. **纹理视图仍有边界项。** texel buffer 的 `Format` / typed buffer / `VkBufferView` 尚未实现；1D/Cube 资源与视图类型也还没扩展。
6. **早期正确性问题仍在。** `CreateBuffer` 对常量缓冲区的对齐仍会改写调用方 desc 并导致 `InitialData` 越界读；D3D12 `CopyResource` 无类型校验；Vulkan `ToVulkanBufferUsageFlags` 的 ShaderResource 没加 `STORAGE_BUFFER_BIT`；push constant 合并索引、SPIR-V 反射、关闭顺序、JobSystem 等问题见《MagicRHI-问题清单》。

## 已完成（保持注意，勿重复排期）

- 交换链过期契约：`AcquireNextImage()` 返回 `UINT32_MAX`，后端不兜底重建（`e6eebbb`）。
- 测试循环改成"先处理尺寸再渲染"（`19004da`）。
- 公共测试设施 `Tests/Common/TestWindow.h`、`TestPaths.h`、`TestFramework.h`（`11f2e84`、`cea1061`）。
- 着色器编译器重构：`BuildShaderArtifacts` + `ShaderBuildRequest`（含宏注入、顶点布局后处理）。
- 命令级拓扑：Vulkan 已接 `VK_EXT_extended_dynamic_state` 的 `vkCmdSetPrimitiveTopologyEXT`，D3D12 的 `IASetPrimitiveTopology` 走 `OMSetPrimitiveTopology`；PSO 拓扑类型仍写死（见待办）。
- Vulkan 根签名 Constants → push constant，下发走 `vkCmdPushConstant`（多个 Constants 参数合并后的偏移问题见问题清单 P1-10）。
- 内存分配器：D3D12 接 D3D12MemoryAllocator、Vulkan 接 VulkanMemoryAllocator；支持 `CreateMemoryPool` 与 `CreateBuffer/CreateTexture` 传入显式 `RHIMemoryPool*`；显式 pool 容量不足时在两端分配前提前报错并返回失败。
- 描述符堆与 CBV/SRV/UAV/Sampler 工厂：见 `12-14 → 12-21` 的历史记录；texture SRV/UAV 现已按 `TextureViewDesc` 取范围。
- 离屏 RTV/DSV 创建、PSO 附件格式校验、`TestOffscreenRender`（本次落地）。
- 新增 `Tests/FeiCuiLiuJin`（全屏三角形 + 程序化着色器样板，双后端验证过）。
- Vulkan 多帧同步（`MAX_FRAMES_IN_FLIGHT = 2`，acquire/render-finished 信号量与 fence 按帧/按图拆分）。
- layout transition 合并：新增 `RHIResourceState::Undefined`，删掉 acquire 后预录 transition 命令缓冲。
- 命令列表构建优化：命令池按帧 `vkResetCommandPool` 复用，后缓冲张数可变。
- 交换链深度策略：`RHISwapChainDepth { Default, ExtraBuffer }`，Vulkan 按 `RHI_MULTI_BUFFERING` 基准加预算并夹到 min/max，D3D12 保持 3 张，真实张数从 `GetBackBufferCount()` 读取。
- 纹理 `InitialState`：`TextureDesc::InitialState` 已进入公共结构，D3D12 与 Vulkan 创建纹理时按它设置初始状态/布局并做 Usage 一致性校验。

## 性能基线（Release，1280×720，VSync 关，5 秒窗口，沿用 12-14 记录）

`FeiCuiLiuJin`（程序化像素着色器，接近满载）：

| 配置 | 后缓冲 | fps | 备注 |
| --- | --- | --- | --- |
| Vulkan `Default` | 3 | 555 | 中位，4 轮交替 |
| Vulkan `ExtraBuffer` | 4 | 630 | +13%，波动 ±1.6% |
| D3D12（忽略期望） | 3 | 654 | 与 Vulkan 4 张差 3.7% |

`TestHelloTriangle`（几何极少，CPU 提交压力大）：Vulkan 3 张约 3,383 fps、D3D12 约 4,370 fps；Vulkan 加到 4 张约 3,607 fps。

结论：Vulkan 与 D3D12 的固定差距几乎全部来自 `vkAcquireNextImageKHR` 的 WSI 往返（流体场景实测 184 µs/帧，D3D12 对应步骤为 0）；加到 4 张后差距从 16% 收敛到 4% 左右。D3D12 加第 4 张没有收益。

## 待办（复核后的口径）

| 缺口 | 预估行数 | 做完能验证什么 |
| --- | --- | --- |
| 纹理上传通路：`CopyBufferToTexture` / `CopyTextureToBuffer`、共享 footprint/RowPitch/SlicePitch 计算、staging buffer + 显式 barrier、`TestTextureUpload` 像素读回 | 350 | CPU 像素上传到纹理并可读回逐像素一致 |
| 描述符绑定接线：D3D12 `SetDescriptorHeaps` + `Set*RootDescriptorTable`；Vulkan `Set*RootDescriptorTable` + 六个 root descriptor 入口；先统一 Vulkan 描述符堆 layout 与根签名 table layout 的映射方案 | 600 | 一个 PSO 能通过描述符表绑定 CBV/SRV/UAV 并在 shader 中读到数据 |
| 纹理视图完善：texel buffer 的 Format / typed buffer / `VkBufferView`，1D/Cube 视情况扩展 | 200 | 指定 mip/layer/format/aspect 的视图可用，texel buffer 可用或收掉配额 |
| PSO 收尾：拓扑类型进 PSO、PATCH 的 tessellation state、MSAA sample count、多 viewport | 150 | 点/线/patch/MRT/MSAA 配置可用 |
| MSAA resolve + mipmap 生成 | 250 | 抗锯齿与 mip 链可用 |
| 间接绘制 / 间接 dispatch | 150 | GPU 驱动的批处理路径 |
| 多交换链（`Present(SwapChain*)` 或每链 requirements）+ Present 过期/遮挡自愈 | 300 | 多窗口呈现、长时间运行能自愈 |
| 正确性/工程化：`CreateBuffer` 的 const 与越界读、Vulkan SRV buffer usage、push constant 合并索引、SPIR-V 反射分类、D3D12 CopyResource 类型校验、CB flag 判断、根签名 range 泄漏、关闭顺序、JobSystem 等 | 700 | 校验层/ASan 干净，长时间运行不崩 |
| 新增测试：纹理上传读回、描述符绑定（两表+非零偏移）、纹理采样、texel buffer、间接绘制、多交换链 | 600 | 上述每条都有回归保护 |
| **合计** | **≈3,300** | |

## 换算

- 剩余代码占比：`3,300 / (22,208 + 3,300) ≈ 13%`，即代码量完成度约 **87%**。
- 功能可用性约 **65%**：最小三角形/清屏/拷贝/着色器编译/PSO/交换链/离屏 RTV/DSV 与 PSO 附件校验可用；但纹理上传与采样、描述符绑定、MSAA/mip/间接/多交换链尚未闭环。
- 当前两个硬点：**纹理上传通路**、**描述符绑定接线（含 Vulkan 两套 layout 统一）**；其后是 PSO 静态状态与高级特性。

## 建议顺序

1. **纹理上传底层 + 读回验证**：先补 `CopyBufferToTexture` / `CopyTextureToBuffer` 和公共 footprint 计算，用 `TestTextureUpload` 做 CPU→纹理→CPU 逐像素校验；之后可再加便捷 `UploadTexture`（staging + barrier + 提交等待）和持久化 staging ring。详细接口约定见《MagicRHI-接口调整方案》第 7 节。
2. **描述符绑定接线**：先定案 Vulkan 侧"描述符堆 set layout 如何对应根签名各 DescriptorTable layout"，再补 D3D12 `SetDescriptorHeaps` + 两端 `Set*RootDescriptorTable`；同步决定 Vulkan root descriptor 的长期方案（推荐先立「table + push constant」约束，暂不硬做 root descriptor）。配一个 CBV 常量表用例验证 shader 读到正确值。
3. **纹理上传 + 采样闭环测试**：上传贴图后配合 Sampler/SRV 描述符与表绑定，做两端逐像素比对的 `TestTextureSample`。
4. **PSO 收尾与高级特性**：拓扑类型/MSAA/tessellation state，再做 MSAA resolve、mipmap 生成、间接绘制、多交换链。
5. **M5/P2 工程化与测试**：尽早清掉《问题清单》里不依赖新功能的正确性问题（CreateBuffer const/越界读、关闭顺序、SPIR-V 反射等），最后统一补测试。

## 与 12-21 版的差异

| 12-21 版 | 现在（12-25） |
| --- | --- |
| 离屏 RTV/DSV 无公共入口，深度测试与离屏渲染阻塞 | 已落地：`CreateRenderTargetView / CreateDepthStencilView` + 双后端实现 + `TestOffscreenRender` |
| 附件格式不在描述里，PSO 无法与 Rendering 比对 | 已落地：PSO 缓存附件格式，BeginRendering 记录绑定视图格式，图形 PSO 仅允许在渲染范围内绑定并校验匹配 |
| `TextureViewDesc` 尚未落地，纹理 SRV/UAV 固定全 mip/layer | 已落地：`TextureViewDesc` + `ResolveTextureViewDesc`，SRV/UAV/RTV/DSV 共用范围描述；aspect 收敛为 Color/Depth/DepthStencil |
| 纹理上传通路缺失 | 仍是当前第一顺位；已确定接口与测试设计（第 7 节） |
| 基数 106 文件 / 17,413 行 | 114 文件 / 18,914 行（不含 `d3dx12.h`；含约 22,208 行） |