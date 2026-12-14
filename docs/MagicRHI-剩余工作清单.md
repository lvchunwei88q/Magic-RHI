# MagicRHI 剩余工作清单（按代码量估）

> 2026-12-08 初版；**2026-12-11 逐条复核**（对照双后端源码 + 提交 `2ef3578`）；**2026-12-14 二次复核**（对照 `4849646`，补入同步重构、layout 合并、交换链深度与性能基线）。修订处在文末「与初版的差异」里逐条列出。
> 目标口径：RTV/DSV 与深度、模板缓冲可用，贴图可创建并上传，多交换链可建可销，基本渲染 + 常用高级功能齐备。
> 估算方式：双后端源码 + 测试的行数，误差约 ±30%，不含文档。

## 一句话结论

代码已写约 **84%**，按功能可用性只有 **约 45%**。缺口约 **3,930 行**，其中一半是"必须写但没有技术惊喜"的连线与测试。

真正卡住一切的不是新 API，而是**三个只分配描述符索引、不写描述符内容的空壳函数**：纹理 SRV / RTV / DSV 的创建入口都存在，函数体是空的。这是"深度"和"贴图"两条线的共同前置。

## 现状基数（实测，2026-12-14）

| 模块 | 文件数 | 行数 |
| --- | --- | --- |
| `Runtime/RHI`（公共层 + ShaderCompiler + Loader） | 27 | 4,508 |
| `Runtime/D3D12RHI` | 30 | 7,253 |
| `Runtime/VulKanRHI` | 30 | 6,457 |
| `Tests`（.cpp/.h，不含 HLSL） | 9 | 1,665 |
| **合计** | **96** | **19,883** |

与 12-11 相比总量几乎持平：新增了交换链深度与同步逻辑，同时删掉了约 125 行的 VK acquire 后过渡命令缓冲（见下）。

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
- **P1-7 完成一半**：Vulkan 已接 `VK_EXT_extended_dynamic_state` 的 `vkCmdSetPrimitiveTopologyEXT`（`CommandListVK_InputAssembly.cpp:65`），命令级拓扑可用；D3D12 的 `IASetPrimitiveTopology` 也走 `OMSetPrimitiveTopology`，命令级可用。但两端 PSO 的拓扑类型仍写死三角形（D3D12 `RHIPipelineStateD3D12.cpp:294` 明确挂着 `// TODO`），点/线/细分 PSO 仍不可用。
- **Vulkan 根签名 Constants → push constant**（`RHIRootSignatureVulKan.cpp:316-337`），下发走 `vkCmdPushConstants`（`CommandListVK_RootSignature.cpp:165`）
- D3D12 采样器可用（`RHIResourceD3D12.cpp:146`）
- 新增 `Tests/FeiCuiLiuJin`（全屏三角形 + 程序化着色器样板，双后端验证过）
- **Vulkan 多帧同步**（`98412a3`、`1c52762`、`0eb983e`、`0de483b`）：`MAX_FRAMES_IN_FLIGHT = 2`，acquire semaphore 按在飞帧、render-finished semaphore 按后缓冲图张数、fence 按在飞帧；`BeginFrame` 等 fence 再 reset，`EndFrame` 轮转索引。VVL 的 `01779` / `03238` / 缺 acquire wait 等一批错误全部清零。
- **layout transition 合并**（`932f464`）：新增 `RHIResourceState::Undefined`（layout→`UNDEFINED`、access→0、stage→`TOP_OF_PIPE`），删掉 `InitializeImageLayoutAfterAcquire` / `VkEnsureTransitionCommandBuffers` / `VkCreateTransitionCommandPool` 三个函数（约 −125 行），acquire 后不再预录 transition。
- **命令列表构建优化**（`99fe8e5`）：`ONE_TIME_SUBMIT` 已移除，命令池按帧 `vkResetCommandPool` 复用，后缓冲张数可变。
- **交换链深度策略**（`88c4df9`、`28e05ab`、`269a432`）：`RHISwapChainDepth { Default, ExtraBuffer }` 挂在 `SwapChainDesc::Depth` 上；Vulkan 以 `RHI_MULTI_BUFFERING` 为基准、`ExtraBuffer` 再加 1 张，再夹到 `minImageCount`/`maxImageCount`（`minImageCount` 在不同驱动上会读到 2 或 3，不能用 `minImageCount + N` 表达张数）；D3D12 有意忽略该期望，保持 3 张。真实张数以 `GetBackBufferCount()` 为准。

## 性能基线（Release，1280×720，VSync 关，5 秒窗口）

`FeiCuiLiuJin`（程序化像素着色器，接近满载）：

| 配置 | 后缓冲 | fps | 备注 |
| --- | --- | --- | --- |
| Vulkan `Default` | 3 | 555 | 中位，4 轮交替 |
| Vulkan `ExtraBuffer` | 4 | 630 | +13%，波动 ±1.6% |
| D3D12（忽略期望） | 3 | 654 | 与 VK 4 张差 3.7% |

`TestHelloTriangle`（几何极少，CPU 提交压力大）：VK 3 张约 3,383 fps、D3D12 约 4,370 fps；VK 加到 4 张约 3,607 fps。

结论：VK 与 D3D12 的固定差距**几乎全部来自 `vkAcquireNextImageKHR` 的 WSI 往返**（流体场景实测 184 µs/帧，D3D12 对应步骤为 0）；加到 4 张后差距从 16% 收敛到 4% 左右，剩下的部分是 Windows 上 Vulkan WSI 的地板价，压不下去。D3D12 加第 4 张没有收益（延迟由 fence 深度决定，多一张只增延迟）。

## 待办（复核后的口径）

| 缺口 | 对应编号 | 预估行数 | 做完能验证什么 |
| --- | --- | --- | --- |
| 纹理 SRV / RTV / DSV 工厂补实 + 格式/aspect 判定 | N16（改写） | 250 | 深度与离屏 RT 第一次真正可用 |
| 纹理描述符接线：imageInfo、D3D12 类型分派、采样器槽位 | P1-11、P1-12、P1-13 | 300 | 贴图能被采样、能当 UAV 写 |
| 表绑定 / 非零 offset / root descriptor（VK 三处 TODO） | P1-1、P1-2、P1-10 | 500 | 多表、多资源、非零偏移都绑对 |
| 纹理上传通路（`CopyBufferToTexture` + staging + 屏障） | 新增 | 350 | 贴图里真的有像素 |
| Vulkan `CreateSamplerState` | P1-3 | 80 | 采样器不再返回空指针（`RHIResourceVulKan.cpp:195`） |
| 拓扑收尾：两端 PSO 的拓扑类型转换、PATCH_LIST 的 tessellation state、无扩展时的退化 | P1-7 余量 | 90 | 点/线/patch 拓扑都能用 |
| 多交换链（`Present(SwapChain*)` + 每链 requirements） | 新增 | 250 | 两个窗口各自呈现 |
| MSAA resolve + mipmap 生成 | 新增 | 220 | 抗锯齿与 mip 链可用 |
| 间接绘制 | 新增 | 140 | GPU 驱动的批处理路径 |
| M5 子资源 / Map 范围 / InitialState 收尾 | M5、P1-9、P2-13 | 250 | 回读、上传、子资源语义一致 |
| P2 工程化（描述符池回收、关闭顺序、sub-allocation、Present 自愈） | P2-5/7/9/10/11 | 600 | 敢放进长时间运行的程序 |
| 新增测试（view / 深度 / 上传 / 采样 / 间接） | — | 900 | 上述每条都有回归保护 |
| **合计** | | **≈ 3,930** | |

## 换算

- 剩余代码占比：`3930 / (19883 + 3930) ≈ 17%`
- 按功能可用性约 45%（补完视图描述符 → 60%，加上传与采样器 → 75%，再加表绑定 → 85%）
- 三个真正的硬点：**纹理视图描述符是空壳**、**纹理上传入口缺失**、**Vulkan 采样器返回 nullptr**
- 架构级项降级：并行多交换链仍然不支持（`Present()` 无参，`RHICommandList.h:409`），但它不再排第一顺位——先把单链跑通更有价值
- 性能项已经收尾：同步、layout、交换链深度都已落地，剩下的 `vkAcquireNextImageKHR` 是平台地板，不再计入待办

## 建议顺序（更新）

1. **视图描述符落地**：补三个空壳函数 + aspect/格式判定，配一个"建深度纹理 → 清 1.0 → 开深度测试画两层三角形"的用例。一处改动同时解开 RTV、DSV、深度、模板。
2. **纹理上传 + Vulkan 采样器**：`CopyBufferToTexture` + staging + 布局转换，与 `vkCreateSampler` 一起做，最后用 `TestTextureSample` 两端逐像素比对。
3. **表绑定 / 根描述符**：VK 三处 `TODO: Implement this method`（`CommandListVK_RootSignature.cpp:112/121/130`）与 `SetGraphicsRootDescriptorTable` 里固定 `{Standard, 0}`、忽略 offset 的写法一起改；建议先立"Vulkan 只支持 descriptor table + push constant"的约束，别硬做 root descriptor。
4. **M5 / P2 工程化 + 测试**：放在功能齐了之后，否则测试要跟着改两遍。多帧 fence 已完成，剩下的 P2 项是描述符池回收、关闭顺序、sub-allocation、Present 侧自愈。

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

### 12-14 二次复核的改动

| 12-11 版 | 现在 |
| --- | --- |
| 「已完成」8 项 | 11 项：补入 VK 多帧同步、layout transition 合并、命令列表构建优化、交换链深度策略 |
| 无性能章节 | 新增「性能基线」：两端 Release 实测与 `vkAcquireNextImageKHR` 归因 |
| 待办含「多帧 fence」700 行 | 该条已完成，P2 工程化降为 600 行，合计 ≈ 3,930 |
| 基数 97 文件 / 19,949 行 | 96 文件 / 19,883 行 |
