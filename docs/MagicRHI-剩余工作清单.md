# MagicRHI 剩余工作清单（按代码量估）

> 2026-12-08 初版；**2026-12-11 逐条复核**（对照双后端源码 + 最近提交 `2ef3578`）。修订处在文末「与初版的差异」里逐条列出。
> 目标口径：RTV/DSV 与深度、模板缓冲可用，贴图可创建并上传，多交换链可建可销，基本渲染 + 常用高级功能齐备。
> 估算方式：双后端源码 + 测试的行数，误差约 ±30%，不含文档。

## 一句话结论

代码已写约 **83%**，按功能可用性只有 **约 45%**。缺口约 **4,000 行**，其中一半是"必须写但没有技术惊喜"的连线与测试。

真正卡住一切的不是新 API，而是**三个只分配描述符索引、不写描述符内容的空壳函数**：纹理 SRV / RTV / DSV 的创建入口都存在，函数体是空的。这是"深度"和"贴图"两条线的共同前置。

## 现状基数（实测，2026-12-11）

| 模块 | 文件数 | 行数 |
| --- | --- | --- |
| `Runtime/RHI`（公共层 + ShaderCompiler + Loader） | 28 | 4,470 |
| `Runtime/D3D12RHI` | 30 | 7,249 |
| `Runtime/VulKanRHI` | 30 | 6,570 |
| `Tests`（.cpp/.h，不含 HLSL） | 9 | 1,660 |
| **合计** | **97** | **19,949** |

## 关键发现：视图描述符是空壳（初版 N16 的真实位置）

初版写的是"视图句柄里没有真 `VkImageView`/CPU handle"，**这句是错的**——视图类里句柄是真的（`RenderTargetViewVulKan`/`DepthStencilViewVulKan` 都持有 `VkImageView` 并在析构里销毁）。真正缺的是创建它们的工厂：

| 位置 | 现状 |
| --- | --- |
| `VulKanRHI/Private/DescriptorViewVulKan.cpp:90` `CreateStandardHeapDescriptorView(RHITexture*, …)` | 只有 `m_pStandardHeap->Allocate()`，没建 `VkImageView`、没 `vkUpdateDescriptorSets` |
| 同文件 `CreateRTVHeapDescriptorView(RHITexture*)` / `CreateDSVHeapDescriptorView(RHITexture*)` | 同上，只 `Allocate()` |
| `D3D12RHI/Private/DescriptorViewD3D12.cpp:91` `CreateStandardHeapDescriptorView(RHITexture*, …)` | 只 `Allocate()`，而且分的是 **sampler heap**（顺手记一笔，疑似 P1 级错误） |
| 同文件 `:111` `CreateRTVHeapDescriptorView` / `CreateDSVHeapDescriptorView` | 只 `Allocate()` |
| 对照：`RHIBuffer` 版本 | **真实现**（`DescriptorViewVulKan.cpp:31` 起、`DescriptorViewD3D12.cpp:7` 起），CBV/SRV/UAV 都真建并写进堆 |

消费端反而是齐的，所以补函数体就能立刻见效：

- `RHIRenderingDesc::DepthStencil`（`RHIDefinitions.h:218-232`）
- Vulkan `BeginRendering` 的深度附件分支（`CommandListVK_OutputMerger.cpp:93` 起，含布局、load/store、尺寸校验）
- `ClearDepthStencilView`（`CommandListVK_Clear.cpp:46`、`CommandListDX12_Clear.cpp:52`）
- `SetDSVDescriptor`（`DescriptorHeapVulKan.cpp:447`、`DescriptorHeapD3D12.cpp:152`）

深度格式的 aspect 判定要在这里一并做：`VK_IMAGE_ASPECT_DEPTH_BIT`，`D24S8`/`D32S8` 再加 `STENCIL_BIT`；交换链里的 `COLOR_BIT` 是写死的（`SwapChainVulkan.cpp:423`），不能照抄。

## 已完成（初版之后落地，勿重复排期）

- 交换链过期契约：`AcquireNextImage()` 返回 `UINT32_MAX`，后端不兜底重建（`e6eebbb`）
- 测试循环改成"先处理尺寸再渲染"（`19004da`）
- 公共测试设施 `Tests/Common/TestWindow.h`、`TestPaths.h`、`TestFramework.h`（`11f2e84`、`cea1061`）
- 着色器编译器重构：`BuildShaderArtifacts` + `ShaderBuildRequest`（含宏注入、顶点布局后处理）
- **P1-7 拓扑**：D3D12 已全量转换（`CommandListDX12_InputAssembly.cpp:77`，含 1-32 patch list）；Vulkan 已接 `VK_EXT_extended_dynamic_state` 的 `vkCmdSetPrimitiveTopologyEXT`（`CommandListVK_InputAssembly.cpp:47`）
- **Vulkan 根签名 Constants → push constant**（`RHIRootSignatureVulKan.cpp:316-337`），下发走 `vkCmdPushConstants`（`CommandListVK_RootSignature.cpp:165`）
- D3D12 采样器可用（`RHIResourceD3D12.cpp:146`）
- 新增 `Tests/FeiCuiLiuJin`（全屏三角形 + 程序化着色器样板，双后端验证过）

## 待办（复核后的口径）

| 缺口 | 对应编号 | 预估行数 | 做完能验证什么 |
| --- | --- | --- | --- |
| 纹理 SRV / RTV / DSV 工厂补实 + 格式/aspect 判定 | N16（改写） | 250 | 深度与离屏 RT 第一次真正可用 |
| 纹理描述符接线：imageInfo、D3D12 类型分派、采样器槽位 | P1-11、P1-12、P1-13 | 300 | 贴图能被采样、能当 UAV 写 |
| 表绑定 / 非零 offset / root descriptor（VK 三处 TODO） | P1-1、P1-2、P1-10 | 500 | 多表、多资源、非零偏移都绑对 |
| 纹理上传通路（`CopyBufferToTexture` + staging + 屏障） | 新增 | 350 | 贴图里真的有像素 |
| Vulkan `CreateSamplerState` | P1-3 | 80 | 采样器不再返回空指针（`RHIResourceVulKan.cpp:195`） |
| 拓扑收尾：PATCH_LIST 的 tessellation state、无扩展时的退化 | P1-7 余量 | 60 | 点/线/patch 拓扑都能用 |
| 多交换链（`Present(SwapChain*)` + 每链 requirements） | 新增 | 250 | 两个窗口各自呈现 |
| MSAA resolve + mipmap 生成 | 新增 | 220 | 抗锯齿与 mip 链可用 |
| 间接绘制 | 新增 | 140 | GPU 驱动的批处理路径 |
| M5 子资源 / Map 范围 / InitialState 收尾 | M5、P1-9、P2-13 | 250 | 回读、上传、子资源语义一致 |
| P2 工程化（多帧 fence、描述符池回收、关闭顺序、sub-allocation） | P2-1/2/5/9/10/11 | 700 | 敢放进长时间运行的程序 |
| 新增测试（view / 深度 / 上传 / 采样 / 间接） | — | 900 | 上述每条都有回归保护 |
| **合计** | | **≈ 4,000** | |

## 换算

- 剩余代码占比：`4000 / (19949 + 4000) ≈ 17%`
- 按功能可用性约 45%（补完视图描述符 → 60%，加上传与采样器 → 75%，再加表绑定 → 85%）
- 三个真正的硬点：**纹理视图描述符是空壳**、**纹理上传入口缺失**、**Vulkan 采样器返回 nullptr**
- 架构级项降级：并行多交换链仍然不支持（`Present()` 无参，`RHICommandList.h:409`），但它不再排第一顺位——先把单链跑通更有价值

## 建议顺序（更新）

1. **视图描述符落地**：补三个空壳函数 + aspect/格式判定，配一个"建深度纹理 → 清 1.0 → 开深度测试画两层三角形"的用例。一处改动同时解开 RTV、DSV、深度、模板。
2. **纹理上传 + Vulkan 采样器**：`CopyBufferToTexture` + staging + 布局转换，与 `vkCreateSampler` 一起做，最后用 `TestTextureSample` 两端逐像素比对。
3. **表绑定 / 根描述符**：VK 三处 `TODO: Implement this method`（`CommandListVK_RootSignature.cpp:112/121/130`）与 `SetGraphicsRootDescriptorTable` 里固定 `{Standard, 0}`、忽略 offset 的写法一起改；建议先立"Vulkan 只支持 descriptor table + push constant"的约束，别硬做 root descriptor。
4. **M5 / P2 工程化 + 测试**：放在功能齐了之后，否则测试要跟着改两遍。

## 与初版的差异

| 初版 | 复核结论 |
| --- | --- |
| N16「视图句柄里没有真 `VkImageView`/CPU handle」，450 行 | 句柄是真的，缺的是工厂函数体；改写为 250 行 |
| P1-7「拓扑类型写死」，40 行 | D3D12 已全量转换、VK 已接动态拓扑；只剩 patch list 与退化路径，60 行 |
| P1-11/12/13 合计 600 行 | 与"视图空壳"有重叠，去重后 300 行 |
| P1-3 Vulkan 采样器 140 行 | 映射函数已存在，实际约 80 行 |
| 三个硬点含「并行多交换链架构上不成立」 | 换成「纹理视图描述符是空壳」；多交换链降为架构项 |
| 未记录已完成项 | 新增「已完成」一节（8 项），避免重复排期 |
| 合计 ≈ 4,540 行 | ≈ 4,000 行 |
