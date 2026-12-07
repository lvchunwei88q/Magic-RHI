# MagicRHI 问题清单（D3D12 / Vulkan 双后端）

> 当前基线：HEAD `f862722`，`VERSION` 0.6.5.22。2026-12-05 复核以实际构建 + 运行 `TestHelloTriangle`、`TestSwapChain`、`TestBufferCopy`、`TestShaderCompile` 为依据，逐条回读源码确认。
> 核对方式：对照 Core、公共 RHI、D3D12 与 Vulkan 后端、CMake 测试目标和现有测试源码。2026-12-07 当前工作区 Debug 全量构建通过，五个测试目标（含新增 `TestTextureCreate`）实跑通过。
> 范围：**已闭环的条目已移出清单**，编号保留不重排（空缺即已移出），便于与旧版本对照；现存 **36 条** + N1~N3、N5、N7~N14、N16（N15 已于 2026-12-07 闭环）。2026-12-05 闭环 5 条：P1-4、P1-6、P1-8、P1-15、P1-20，见[附录 B](#附录-b2026-12-05-本轮闭环)；2026-12-06 闭环 P2-6，见[附录 C](#附录-c2026-12-06-显式渲染范围落地)；2026-12-07 闭环 N15，见[附录 D](#附录-d2026-12-07-纹理创建落地)。

---

## 0. 一句话结论

接口按 D3D12 语义建模：**D3D12 后端是透传方，Vulkan 后端是翻译方**。2026-12-05 起固定功能状态改为**值语义**：`RHIRasterizerState / RHIBlendState / RHIDepthStencilState` 三个空类已删除，换成 `RHIDefinitions.h` 中的描述结构；D3D12 的 Blend/Rasterizer/DepthStencil 转换函数已全部实现，两端对同一描述产生一致结果。

当前最硬的阻塞是**深度链路**：`Device` 没有纹理创建入口，`CreateDSVHeapDescriptorView` 只占槽位，`ClearDepthStencilView` 两端为空。三者叠加导致**无法构造并使用深度缓冲**，3D 场景做不了。

链路后面还有一批未通的环节：纹理/采样器描述符只占槽不建 view、root-level CBV/SRV/UAV 未实现、descriptor set 绑错堆与偏移、Buffer SRV 的 descriptor type 与 usage 不匹配等（详见第 1、2 节）。底层生命周期/并发/性能问题（描述符池回收、关闭顺序、JobSystem 队列遗弃、Buffer 边界等）在「能出图」之后仍会继续咬人。

---

## 1. 总览

现存 **36 条**（原 48 条中 12 条已移出），另有文末未编号条目 N1~N3、N5、N7~N16。状态口径：**未修复** / **部分修复**（写清还缺哪一半）。

**剩余统计（2026-12-06）**：P0 部分修复 1（P0-3，仅缺索引缓冲）、P1 未修复 15、P2 未修复 14 / 部分修复 2（P2-7、P2-14）、P3 未修复 4（P3-1、P3-2、P3-4、P3-5）。

| 编号 | 级别 | 状态 | 位置 | 问题 | 后果 |
|---|---|---|---|---|---|
| P0-3 | 阻塞 | 部分修复 | `VulKanRHI/Private/CommandList/CommandListVK_InputAssembly.cpp:104-106` | `IASetIndexBuffer` 空函数体，`DrawIndexed` 没有 `vkCmdBindIndexBuffer` | 索引绘制不可用；非索引绘制已可出图 |
| P1-1 | 功能缺失 | 未修复 | `VulKanRHI/Private/CommandList/CommandListVK_RootSignature.cpp:107-132,211-236` | 六个 root CBV/SRV/UAV 绑定全 `// TODO` | 根描述符调用未发出绑定命令，表绑定另见 P1-2 |
| P1-2 | 逻辑错误 | 未修复 | `VulKanRHI/Private/CommandList/CommandListVK_RootSignature.cpp:92-95,196-199` | 绑 descriptor set 时把 heap 写死成 `{Standard,0}`，且忽略 `offsetInDescriptorsFromTableStart` | 多表/带偏移时绑到同一份错误 set |
| P1-3 | 功能缺失 | 未修复 | `VulKanRHI/Private/RHIResourceVulKan.cpp:110-117` | `CreateSamplerState` 直接 `return nullptr`，`DeleteSamplerState` 空 | 采样器永不可用，写 descriptor 必带空指针 |
| P1-5 | 功能缺失 | 未修复 | `VulKanRHI/Private/CommandList/CommandListVK_Clear.cpp:36-38` | `ClearDepthStencilView` 空函数体 | 深度/模板无法 clear |
| P1-7 | 逻辑错误 | 未修复 | `D3D12RHI/Private/RHIPipelineStateD3D12.cpp:294` | `PrimitiveTopologyType` 写死 `D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE` | 点/线/细分拓扑无法用 |
| P1-9 | 内存安全 | 未修复 | `VulKanRHI/Private/RHIResourceVulKan.cpp:126,144`、`D3D12RHI/Private/RHIResourceD3D12.cpp:177,186` | CB 尺寸按 256 对齐后，`memcpy` 仍用对齐后大小拷贝 `InitialData` | 调用方只提供原尺寸缓冲区 → **越界读**（两个后端都有） |
| P1-10 | 逻辑错误 | 未修复 | `VulKanRHI/Private/RHIRootSignatureVulKan.cpp:315-330,342`、`CommandListVK_RootSignature.cpp:149,253` | push-constant range 索引在合并前保存、合并后使用 | 多个 Constants 参数时偏移/范围错位，常量互相覆盖 |
| P1-11 | 功能缺失 | 未修复 | `VulKanRHI/Private/DescriptorViewVulKan.cpp:90-108` | 纹理/采样器描述符入口只 `Allocate()` 一个槽位，不建 `VkImageView`/`VkSampler`、不写 descriptor | 句柄「看起来有效」但无法绑到 GPU |
| P1-12 | 逻辑错误 | 未修复 | `VulKanRHI/Private/RHIResourceVulKan.cpp:37-38`、`DescriptorHeapVulKan.cpp:275` | Buffer SRV 写成 `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`，但创建时只声明了 `STORAGE_TEXEL_BUFFER` / `UNIFORM_TEXEL_BUFFER` | 违反 usage/descriptor 匹配，校验层报错、采样读不到 |
| P1-13 | 功能缺失 | 未修复 | `D3D12RHI/Private/DescriptorViewD3D12.cpp:91-109` | 纹理描述符从 **sampler 堆** 分配，`Type` 被忽略，不创建 SRV/UAV；`CreateSamplerHeapDescriptorView` 也只占槽不建 sampler | 句柄属于错误的堆类型，必然绑不上 |
| P1-14 | 正确性 | 未修复 | `D3D12RHI/Private/CommandList/CommandListDX12_Resource.cpp:9-10` | `CopyResource` 对 `RHIResource*` 做 `static_cast<BufferD3D12*>`，无类型校验 | 传纹理进去即 UB，访问错误的资源指针 |
| P1-16 | 功能缺失 | 未修复 | `D3D12RHI/Private/CommandList/CommandListDX12_Clear.cpp:14-17` | `ClearDepthStencilView` 空函数体（只有 `// TODO`） | 深度/模板无法 clear（VK 侧同样空，见 P1-5） |
| P1-17 | 逻辑错误 | 未修复 | `D3D12RHI/Private/RHIResourceD3D12.cpp:173-175` | 对齐判断用 `flag == BufferBindFlag::ConstantBuffer`（相等），组合标志会漏 | CB + 其他标志组合时不对齐，CBV 无效；VK 侧用的是 `EnumHasAnyFlags`，是对的 |
| P1-18 | 正确性 | 部分修复 | `VulKanRHI/Private/CommandList/CommandListVK_ResourceBarrier.cpp`（`GetAspectMask`） | barrier 的 aspect 已按 `TextureVulKan` 的真实格式判断（2026-12-07）；但 `VkImageView` 创建时仍缺同一套判断（N16） | D16/D32 的 barrier 不再非法；视图 aspect 仍待补 |
| P1-19 | 正确性 | 未修复 | `RHI/Private/RHIShaderCompiler/RHISPIRVGenerationReflection.cpp:153-154` | push constant 被当作普通 descriptor 读 `DescriptorSet`/`Binding` decoration | 缺省拿到 0/0，混进 `resourcesBySet[0]` 与真实资源冲突 |
| P2-1 | 性能/语义 | 未修复 | `VulKanRHI/Internal/RHICommandListVulKan.h:238`、`RHICommandListVulKan.cpp:187,230,241` | 只有 1 个 `m_inFlightFence`，3 个后备缓冲被串行化 | 实际只有 1 帧在飞，CPU/GPU 无法重叠 |
| P2-2 | 资源管理 | 未修复 | `VulKanRHI/Private/RHICommandListVulKan.cpp:191-204,225` | 信号量按 `imageIndex` 建，fence 只有 1 个；resize 时旧信号量不销毁 | 同步模型自相矛盾；窗口来回改尺寸会漏信号量 |
| P2-3 | 语义隐患 | 未修复 | `D3D12RHI/Private/RHICommandListD3D12.cpp:229,240,251` | 提交时写 `m_FrameFenceValues[m_CurrentFrameIndex]`，但槽号要到 `EndFrame` 才更新 | 记进数组的其实是上一帧槽位，能跑但语义错 |
| P2-4 | 性能 | 未修复 | `D3D12RHI/Private/RHIResourceD3D12.cpp:261`、`VulKanRHI/Private/RHIResourceVulKan.cpp:202` | `CreateBuffer` 内部为了上传初始数据直接 `WaitForGPU` | 加载期完全同步，无异步上传 |
| P2-5 | 性能/扩展性 | 未修复 | `VulKanRHI/Private/RHIResourceVulKan.cpp:94` | 每个 buffer 一次 `vkAllocateMemory` | 无 sub-allocation，资源数量受 `memoryTypeCount` 限制 |
| P2-7 | 健壮性 | 部分修复 | `VulKanRHI/Private/SwapChainVulkan.cpp:145-156,167-190`、`D3D12RHI/Private/SwapChainD3D12.cpp:153-174`；Present 侧 `RHICommandListVulKan.cpp:270-273`、`RHICommandListD3D12.cpp:262-273` | 两侧都补了 `Resize` 重建路径（VK 在 `AcquireNextImage` 遇 OUT_OF_DATE 时触发，且 `Resize` 内先 `vkDeviceWaitIdle`；D3D12 由测试 WM_SIZE 触发）；但 **Present 侧仍无 OUT_OF_DATE / SUBOPTIMAL / 遮挡的重建处理**，VK 只打警告，D3D12 只判 DEVICE_REMOVED/RESET | Present 返回过期/遮挡时仍不会自动重建；尺寸以外的路径仍可能持续异常 |
| P2-8 | 性能 | 未修复 | `VulKanRHI/Private/RHICommandListVulKan.cpp:95-103`、`Internal/RHICommandListVulKan.h:62` | 每次 `CreateCommandList` 都 `vkAllocateCommandBuffers(1)`，析构 `= default` 不释放 | 每帧新建 command buffer，长期碎片化 |
| P2-9 | 资源泄漏 | 未修复 | `VulKanRHI/Private/DescriptorHeapVulKan.cpp:109-117` | `Free` 只清本地记录，全程没有 `vkFreeDescriptorSets` / `vkResetDescriptorPool` | 反复分配/释放持续消耗池，最终耗尽 |
| P2-10 | 生命周期 | 未修复 | `VulKanRHI/Private/RHIVulKan.cpp:893-903,915` | `Shutdown` 先 reset 4 个描述符堆与 3 个队列，之后才 `vkDeviceWaitIdle` | 已提交命令仍引用这些 set 时销毁，违反 Vulkan 生命周期 |
| P2-11 | 生命周期 | 未修复 | `D3D12RHI/Private/RHID3D12.cpp:278-285`；队列析构 `RHICommandListD3D12.cpp:203` | `Shutdown` 先 reset 4 个堆，队列析构里才 `WaitForGPU` | 堆先于 GPU 完成销毁，属同步责任错位 |
| P2-12 | 内存泄漏 | 未修复 | `D3D12RHI/Private/RHIRootSignatureD3D12.cpp:45` | `TranslateRanges` 里 `new[]`，序列化后无 `delete[]` | 每建一次根签名泄漏 range 数组 |
| P2-13 | 语义错误 | 未修复 | `D3D12RHI/Internal/RHIResourceD3D12.h:63-88` | Readback 已声明读取范围。Upload 的 `Unmap` 仍报告零字节写入 | CPU 写入范围仍无法如实交给驱动 |
| P2-14 | 正确性 | 部分修复 | `VulKanRHI/Private/RHIResourceVulKan.cpp:269-298`、`CommandListVK_Resource.cpp:181-201` | Readback `Map` 已 invalidate，`CopyBufferRegion` 已补 transfer-to-host 屏障，双后端回归通过 | `CopyResource` 等其他写入入口仍需单独提供或验证 CPU 可见性依赖 |
| P2-15 | 正确性 | 未修复 | `Core/Private/Jobsystem/JobSystem.cpp:70-81,131-137,174-196` | `Uninstall` 置 `running=false` 后 join；`WorkerLoop` 的 `while(running)` 使每个线程最多再多跑 1 个任务就退出，队列剩余任务无人消费（`ExecuteTask:156-172` 已补异常捕获，只是不再拖垮线程） | 等待这些任务句柄的 `Wait` 永久空转（`yield` 死循环） |
| P2-16 | 死锁 | 未修复 | `Core/Private/Jobsystem/JobSystem.cpp:102-106` | `ScheduleBatch` 持 `queueMutex` 时调用用户工厂 `factory(i)` | 工厂内再 `Schedule` 即重入非递归锁 → 死锁 |
| P2-19 | 越界访问 | 未修复 | `D3D12RHI/Private/DescriptorHeapD3D12.cpp:46-54`、`VulKanRHI/Private/DescriptorHeapVulKan.cpp:119-130` | `GetDescriptorHeapView` 校验了句柄类型但没校验 `index < Capacity`；**两个后端都缺**（原描述称"VK 侧有该检查"不成立：`DescriptorHeapVulKan.cpp:94` 在 `Free` 里，不是同一个函数） | 越界索引访问 `m_Descriptors[index]` |
| P3-1 | 构建隐患 | 未修复 | `VulKanRHI/Public/RHIVulKan.h:8,12`；`Internal/RHICommandListVulKan.h:4`、`Internal/RHIResourceVulKan.h:3`、`Internal/DescriptorHeapVulKan.h:3`、`Internal/RHIRootSignatureVulKan.h:5`、`Internal/RHIPipelineStateVulkan.h:4`、`Public/RHIFormatVulkan.h:4` | `VK_USE_PLATFORM_WIN32_KHR` 用 `#define` 写在 `#include <vulkan/vulkan.h>` **之后**；Linux 分支的 `VK_USE_PLATFORM_WAYLAND_KHR` 同样在 include 之后 | 目前靠显式 `#include <vulkan/vulkan_win32.h>` / `<vulkan/vulkan_wayland.h>` 兜住声明，能编过；但 `vulkan.h` 自身的平台分支未启用，包含顺序仍敏感 |
| P3-2 | 可维护性 | 未修复 | `CommandListVK_*` 全体（例 `CommandListVK_RootSignature.cpp:73,77,141`） | 失败路径混用「静默 `return`」和 `ThrowErrorMessage` | 半成品不报错，只能靠校验层兜底 |
| P3-4 | 测试 | 未修复 | `Tests/TestHelloTriangle/TestHelloTriangle.cpp:257-258` | 断言依赖 `graphicsPSO->IsValid()`，未按后端分支或能力差异给出可读原因 | 后端能力不足时失败点远离真因，只能靠翻代码定位 |
| P3-5 | 测试 | 未修复 | `Tests/TestSwapChain/TestSwapChain.cpp:17,90,100-104` | `WM_DESTROY` 里直接 `return 0`，不发退出消息；循环 `while(true)` 只靠 5 秒超时退出 | 用户关窗后仍向已销毁窗口的交换链提交，直到超时 |

---

## 2. 详细条目

### P0-3 输入装配 —— 仅缺 `IASetIndexBuffer`

**位置**：`Engine/Source/Runtime/VulKanRHI/Private/CommandList/CommandListVK_InputAssembly.cpp:104-106`

**当前状态：部分修复 | 复核 2026-12-04**

拓扑与顶点缓冲已可用：

- `IASetPrimitiveTopology`（`:30-50`）经 `vkCmdSetPrimitiveTopologyEXT` 下发，`ToVkPrimitiveTopology`（`:11-27`）覆盖点/线/三角/邻接/补丁；`ControlPointPatchList` 与「EDS 不可用」两种情况 warning 后跳过（后者是因为没有 EDS 时拓扑被烘进 PSO，无法逐 draw 切换）。
- `IASetVertexBuffers`（`:52-102`）取 `BufferVulKan::GetBuffer()` 走 `vkCmdBindVertexBuffers`：槽位 1:1 映射到 binding 且不压缩（空槽留 `VK_NULL_HANDLE` 表示 unbound），`pOffsets == nullptr` 按 0 处理，越界/全空/命令缓冲未就绪提前返回并 `WarningCapture`。

**剩余缺口**：`IASetIndexBuffer` 为空，`DrawIndexed` 没有 `vkCmdBindIndexBuffer`，索引绘制不可用。

**修法**：

```cpp
vkCmdBindIndexBuffer(m_CommandBuffer, SafeCast<BufferVulKan>(pIndexBuffer)->GetBuffer(), offset,
                     format == RHIIndexFormat::UINT16 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
```

注意三点：入参判空；`bufferOffset` 要满足格式对齐（UINT16 是 2 字节）；D3D12 侧的 `IASetVertexBuffers` 已按 `pOffsets` 构造 `BufferLocation`/`SizeInBytes`（原 P1-15，2026-12-05 闭环），索引缓冲这里应对齐同一套语义。

**验证**：2026-12-04 实跑 HelloTriangle（Vulkan），非索引绘制路径已无 `VUID-vkCmdDraw-None-*` 报错；索引绘制未验证。

---

### P1-1 Vulkan 无 root-level CBV/SRV/UAV

**位置**：`CommandListVK_RootSignature.cpp:107-114`、`:116-123`、`:125-132`（graphics）、`:211-218`、`:220-227`、`:229-236`（compute）

**当前状态：未修复 | 复核 2026-11-12 | 证据 六个函数体均为 `// TODO` + `(void)` 消除未使用参数，如 `:112-113,121-122,130-131,216-217,225-226,234-235`**

**现象**：六个函数体全是 `// TODO`；debug 模式靠 `CHECK_BUFFER_TYPE` 宏打一条 warning。文件顶部 `:30-36` 的注释仍说明这是接口与目标 API 的结构性不匹配，不是漏写。

**为什么值得单独列**：D3D12 允许 root signature 里直接放一个 GPU 虚拟地址的 CBV/SRV/UAV，Vulkan 没有这个概念。另见新增 N3：`BufferVulKan::GetGPUVirtualAddress` 恒返回 0，VK 侧连地址都取不到。

**建议修法**（三选一，按改动量排序）：
1. **每 root 参数一个极小 descriptor set**：在 `RHIRootSignatureVulKan` 里为每个 `RootDescriptor` 类型参数建一个 1-binding set layout，绑定时 `vkUpdateDescriptorSets` 写一条再 `vkCmdBindDescriptorSets`。
2. **`VK_KHR_push_descriptors`**：直接 `vkCmdPushDescriptorSetKHR`，每帧零分配；需查扩展支持并在 device 创建时启用，同时改 `VkPipelineLayoutCreateInfo` 的 `flags |= VK_PIPELINE_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR`。
3. **统一到 descriptor heap/table**：把 root descriptor 在 RHI 层就降级成 table + offset，Vulkan 侧不需要新原语，但会改变上层用法。

> 建议：短期内先在 RHI 层立一条约束「Vulkan 后端只保证 descriptor table + 32bit constants」并在文档里写死。

---

### P1-2 descriptor set 绑定写死了 heap 和 index

**位置**：`CommandListVK_RootSignature.cpp:92-95`（graphics）、`:196-199`（compute）

**当前状态：未修复 | 复核 2026-11-12 | 证据 `:94` 与 `:198`（`{RHIDescriptorHeapType::Standard,0}` 写死）；`layoutInfo`/`tableParam` 取出未用（`:89-90,:193-194`）**

**现象**：
```cpp
        const DescriptorSetLayoutInfo& layoutInfo = m_pCurrentGraphicsRS->GetDescriptorSetLayout(slot.DescriptorSetIndex);
        const RootParameterDesc& tableParam = m_pCurrentGraphicsRS->GetRootParameterDesc(rootParameterIndex);

        // TODO : Implement this method
        DescriptorSetBinding binding;
        if (!pHeap->GetDescriptorSetBinding({RHIDescriptorHeapType::Standard,0},binding)) return;   // ← 写死类型 + 写死 0
```

`layoutInfo`、`tableParam` 取出完全没用，`offsetInDescriptorsFromTableStart`（入参）也被丢弃。

**影响**：只要一个 PSO 里有**两个 descriptor table**，或者表起点不是 0，两次绑定都会绑到同一份 set → 采样到错误资源，且不报错。

**建议修法**：用 `RootParameterDesc` 里的堆类型（而不是常量 `Standard`），用 `offsetInDescriptorsFromTableStart` 定位到具体 `DescriptorSetBinding`；`layoutInfo` 用于校验 binding 数量是否与 layout 匹配。

---

### P1-3 采样器完全不可用

**位置**：`VulKanRHI/Private/RHIResourceVulKan.cpp:110-117`

**当前状态：未修复 | 复核 2026-11-12 | 证据 `:112`（`return nullptr;`）、`:116`（`DeleteSamplerState` 空体）**

```cpp
    std::shared_ptr<RHISamplerState> DeviceVulKan::CreateSamplerState(const SamplerStateDesc& desc)
    {
        return nullptr;
    }

    void DeviceVulKan::DeleteSamplerState(std::shared_ptr<RHISamplerState>& samplerState)
    {
    }
```

**影响**：任何带 `SamplerState` 的 texture descriptor 写进去都是空 `VkSampler`；D3D12 侧 `CreateSamplerState`（`RHIResourceD3D12.cpp:138-163`）正常，所以这是两后端行为不一致，而不只是缺功能。

**建议修法**：`vkCreateSampler`，从 `SamplerStateDesc` 转 `filter`（`min/mag/mipmap`）、`addressMode`（U/V/W）、`maxAnisotropy`、`compareOp`、`borderColor`；`DeleteSamplerState` 里 `vkDestroySampler` 并把 `shared_ptr` 置空。

---

### P1-5 / P1-16 深度模板清除两端都空

> 原合节里的 P1-4、P1-8（`OMSetBlendState` / `OMSetDepthStencilState` 空）已于 2026-12-05 随接口整体删除而闭环，见[附录 B](#附录-b2026-12-05-本轮闭环)。本节只剩 Clear。

#### P1-5 VK 深度模板清除 —— **未修复**

**位置**：`VulKanRHI/Private/CommandList/CommandListVK_Clear.cpp:36-38`

**当前状态：未修复 | 复核 2026-12-05 | 证据 `:37-38`（`ClearDepthStencilView` 空体）**

#### P1-16 D3D12 深度模板清除 —— **未修复**

**位置**：`D3D12RHI/Private/CommandList/CommandListDX12_Clear.cpp:14-17`

**当前状态：未修复 | 复核 2026-12-05 | 证据 `:15-17`（只有 `// TODO`）**

**判断**：两个后端都是空函数体。但这一条现在**排不上优先级**——即使实现了也没法用，因为根本没有可清除的深度缓冲（`Device` 没有 `CreateTexture`，`CreateDSVHeapDescriptorView` 只占槽，见 N15、N16）。它是深度链路最末一环。

**建议修法**：先解决 N15、N16，再实现本条的**两个后端差异**：

- D3D12 一行完事：`m_pCommandList->ClearDepthStencilView(handle, flags, depth, stencil, rectCount, pRects)`，句柄直接来自 DSV 槽；
- Vulkan 没有对应命令，只能用 `vkCmdClearAttachments`，且要求当前渲染实例的 `pDepthAttachment->loadOp == VK_ATTACHMENT_LOAD_OP_LOAD`。如果 `BeginRendering` 的 `LoadOp` 传了 `Clear`，这里就必须改成 `LOAD` 才能让清除命令生效，否则 `vkCmdClearAttachments` 会被忽略——这是最容易踩的坑。

---

### P1-7 D3D12 的 PrimitiveTopologyType 写死

**位置**：`D3D12RHI/Private/RHIPipelineStateD3D12.cpp:294`

**当前状态：未修复 | 复核 2026-12-05 | 证据 `:294` `psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;`**

> 原合节里的 P1-6（三个 `Convert*State` 是空壳）已于 2026-12-05 闭环，见[附录 B](#附录-b2026-12-05-本轮闭环)。本节只剩拓扑类型。

**影响**：点列表、线列表、线带、细分补丁全部被当成三角形拓扑处理。PSO 的 `PrimitiveTopologyType` 与 `IASetPrimitiveTopology` 不一致时，D3D12 校验层会报错；不报错的情况下渲染结果也是错的。

**建议修法**：从 `desc.PrimitiveTopology` 推导（POINT→`POINT`、LINE/LINE_STRIP→`LINE`、TRIANGLE/TRIANGLE_STRIP→`TRIANGLE`、PATCH→`PATCH`）。注意 `PATCH` 还要同时设置 `IBStripCutValue` 之外的 `PrimitiveTopologyType = PATCH` 并在 HS 存在时生效。

---

### P1-9 常量缓冲区初始化越界读（两个后端同源）

**位置**：`VulKanRHI/Private/RHIResourceVulKan.cpp:126,144`、`D3D12RHI/Private/RHIResourceD3D12.cpp:177,186`

**当前状态：未修复 | 复核 2026-11-12 | 证据 VK：`:126`（256 对齐改写 `desc.SizeInBytes`）、`:144`（`memcpy(..., desc.SizeInBytes)`）；D3D12：`:177`（对齐）、`:186`（`memcpy(..., desc.SizeInBytes)`）**

**现象**：`CreateBuffer` 先按常量缓冲区规则把 `desc.SizeInBytes` 对齐到 256，这一步改的是**引用传入的调用方 desc**；随后初始化数据时又用这个**已放大的**尺寸做 `memcpy`。调用方给的 `InitialData` 只按原尺寸分配，于是最多多读 255 字节。本次基线把形参从 `const BufferDesc&` 放宽为 `BufferDesc&`（`RHIInterface.h:112`），后端写回调用方对象成了"合法行为"：同一个 desc 再拿去建 CBV 时 `SizeInBytes` 已被放大（见 N9）。

**影响**：堆越界读（常读到无关数据），理论上可触发崩溃；UB，调试运行时不保证复现。

**建议修法**：进入函数先保存 `const uint64_t providedBytes = desc.SizeInBytes;`，对齐只用于**资源创建尺寸**；`memcpy` 用 `providedBytes`，对齐出来的尾部按需 `memset` 0。两个后端都要改。

---

### P1-10 push-constant 合并后仍用旧索引

**位置**：`VulKanRHI/Private/RHIRootSignatureVulKan.cpp:315-330,342`；消费端 `CommandListVK_RootSignature.cpp:149,253`

**当前状态：未修复 | 复核 2026-11-12 | 证据 `:324`（临时列表下标）、`:327`（`slot.PushRangeIndex = pushRangeIndex`）、`:329`（`PushConstantBaseOffset32 = 0`）、`:342`（`MergePushConstantRanges`）；消费端 `:149,:253`（按旧下标 `GetPushConstantRange`）**

**现象**：每个 `RootParameterType::Constants` 参数在**合并前**把自己的下标存进 slot：
```cpp
    const uint32_t pushRangeIndex = static_cast<uint32_t>(temp_pushConstantRanges.size());
    temp_pushConstantRanges.push_back(pushRange);
    slot.PushRangeIndex = pushRangeIndex;              // :327 记录的是「临时列表」下标
```
随后 `:342` 执行合并，把同 stageFlags 的 range 合并、重排 offset。绑定时却拿旧下标去查新数组：`GetPushConstantRange(slot.PushRangeIndex)`。`:329` 每个参数都从 `offset=0` 起算，合并后本应错开却都写 0。

**影响**：只要有两个及以上 Constants 参数（或合并让数组变短），就会取到错误的 range —— `offset`/`size`/`stageFlags` 全错，`vkCmdPushConstants` 写到错误偏移甚至越界；常量互相覆盖。

**建议修法**：`MergePushConstantRanges` 返回时同步产出「旧下标 →（新下标, 新内偏移）」映射，回写到每个 slot 的 `PushRangeIndex` / `PushConstantBaseOffset32`；不要在 slot 里长期保存临时下标。

---

### P1-11 纹理/采样器描述符只有槽位、没有真正的 view

**位置**：`VulKanRHI/Private/DescriptorViewVulKan.cpp:90-108`

**当前状态：未修复 | 复核 2026-11-12 | 证据 纹理入口 `:97`（`Allocate()`）；采样器入口 `:107`（`Allocate()`）**

**现象**：
```cpp
    RHIDescriptorHandle DeviceVulKan::CreateStandardHeapDescriptorView(RHITexture* Texture, DescriptorRangeType Type)
    {
        if (!m_pStandardHeap || m_pStandardHeap->IsFull()) return RHIDescriptorHandle();
        return m_pStandardHeap->Allocate();     // 只分配槽位，Texture / Type 完全没用
    }
```
采样器入口 `:100-108` 同样只 `Allocate()`。对比同文件 buffer 版本：CBV `:45-51`、SRV `:58-64`、UAV `:70-76` 确实 `new` 视图对象并 `Set*Descriptor`。

**影响**：纹理 SRV/UAV 的句柄是「有效外观的空槽」——`GetDescriptorHeapView` 能取到槽，但里面 `ViewType == RRT_None`，写到 set 里就是空 `imageView`。与 P1-3 叠加，Vulkan 侧目前**完全没有可用的纹理采样路径**。

**建议修法**：创建 `VkImageViewCreateInfo`（`viewType` 由 `desc` 的 1D/2D/3D/Cube 决定、`format` 取 `VkFormat`、`subresourceRange` 按 mip/layer）→ `vkCreateImageView` → 包成 `ShaderResourceViewVulKan` → `SetSRVDescriptor(handle, view)`；采样器同理 `vkCreateSampler`。失败时 `Free(handle)` 并返回空句柄。

---

### P1-12 Buffer SRV 的 descriptor type 与 usage 不匹配

**位置**：`VulKanRHI/Private/RHIResourceVulKan.cpp:37-38`、`DescriptorHeapVulKan.cpp:275`

**当前状态：未修复 | 复核 2026-11-12 | 证据 usage：`:37-38`（SRV 仅 `STORAGE_TEXEL_BUFFER_BIT | UNIFORM_TEXEL_BUFFER_BIT`，无 `STORAGE_BUFFER_BIT`）；写入：`:275`（`VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`）**

```cpp
    if (EnumHasAnyFlags(bindFlags, BufferBindFlag::ShaderResource))
        usage |= VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT;  // 没有 STORAGE_BUFFER_BIT
...
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;   // DescriptorHeapVulKan.cpp:275
```

**影响**：`VK_DESCRIPTOR_TYPE_STORAGE_BUFFER` 要求 buffer 带 `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`。校验层会报 `VUID-VkWriteDescriptorSet-descriptorType-00330` 一类错误；不开校验层则是「绑上了但读不到/读垃圾」。注意 UAV 路径（`:39-40`）带了 `STORAGE_BUFFER_BIT`，与 `:319` 的 `STORAGE_BUFFER` 是匹配的，问题只在 SRV。

**建议修法**：二选一——(a) 把 SRV 写成 `VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER` 并配 `VkBufferView`；(b) 给 `ShaderResource` 补 `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT` 保持 `STORAGE_BUFFER` 语义。选哪个取决于 RHI 层约定的是 structured buffer 还是 typed buffer，建议在 `BufferBindFlag` 注释里写死。

---

### P1-13 / P1-14 / P1-17 D3D12 侧的三处正确性问题

> 原表里的 P1-15（`IASetVertexBuffers` 忽略 `pOffsets`）已于 2026-12-05 闭环，P1-16 已移到上面的 P1-5 节，见[附录 B](#附录-b2026-12-05-本轮闭环)。

| 编号 | 状态 | 位置 | 现象 | 建议 |
|---|---|---|---|---|
| P1-13 | 未修复 | `DescriptorViewD3D12.cpp:91-99,101-109` | `CreateStandardHeapDescriptorView(RHITexture*, Type)` 从 `m_pSamplerHeap` 分配（`:93`），`Type` 未使用（`:98`）；`CreateSamplerHeapDescriptorView:103-108` 也只占槽不建 sampler | 按 `Type` 选堆并 `CreateShaderResourceView`/`CreateUnorderedAccessView`；采样器走 `CreateSampler` |
| P1-14 | 未修复 | `CommandListDX12_Resource.cpp:9-10` | `static_cast<BufferD3D12*>(pDstResource)` / `:10` 源指针，无类型校验 | 先判 `RHIResourceType` 分派到 Buffer/Texture，或在入口拒绝 |
| P1-17 | 未修复 | `RHIResourceD3D12.cpp:173-175` | `flag == BufferBindFlag::ConstantBuffer` 用相等（`:174`） | 改 `EnumHasAnyFlags(flag, BufferBindFlag::ConstantBuffer)`（VK 侧 `RHIResourceVulKan.cpp:122-124` 已是正确写法，可对照） |

> 补充（P1-13）：D3D12 真正的采样器创建在 `RHIResourceD3D12.cpp:138-163`（`CreateSamplerState` 调 `CreateSampler` 并占 sampler 堆槽），是可用的；本条针对的是 `DescriptorViewD3D12` 里按 `SamplerStateDesc` 走的那条占位入口。

---

### P1-18 深度屏障的 aspect 恒带 stencil

**位置**：`VulKanRHI/Private/CommandList/CommandListVK_ResourceBarrier.cpp`（匿名命名空间的 `GetAspectMask`）

**当前状态：部分修复 | 复核 2026-12-07 | barrier 侧已按格式判断，视图侧仍缺**

原实现只接受状态参数，只要涉及 `DepthWrite`/`DepthRead` 就固定返回 `VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT`，不看真实 format：

```cpp
    if (涉及 DepthWrite/DepthRead)
        return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;  // 不看真实 format
```

**影响**：`VK_FORMAT_D16_UNORM`、`VK_FORMAT_D32_FLOAT`（无模板）用 stencil aspect 做 barrier 是非法的，校验层报 `VUID-VkImageMemoryBarrier-image-03319`；不开校验层则是偶发 undefined behavior。

> 2026-12-07 修复一半：`TextureVulKan` 补了 `VkFormat`，`GetAspectMask` 改为 `GetAspectMask(const TextureVulKan*, ...)`，按 `IsDepthFormat` / `IsStencilFormat` 返回 `COLOR_BIT`、`DEPTH_BIT` 或 `DEPTH_BIT|STENCIL_BIT`（拿不到纹理时才退回按状态推断）。剩下一半在 N16——建 `VkImageView` 时必须用同一套判断，否则 aspect 会在视图上再错一次。

**建议修法**：把这段判断提成 `Internal` 的共用 helper，barrier 与 `VkImageView` 创建都调用它，避免两处再次漂移。

---

### P1-19 SPIR-V 反射把 push constant 当普通 descriptor

**位置**：`RHI/Private/RHIShaderCompiler/RHISPIRVGenerationReflection.cpp:146-162`

**当前状态：未修复 | 复核 2026-12-05 | 证据 `:153`（读 `DecorationDescriptorSet`）、`:154`（读 `DecorationBinding`）、`:160`（`resourcesBySet[res.set].push_back(res)`）**

**现象**：push constant 循环（`:146` 起遍历 `resources.push_constant_buffers`）读 `DecorationDescriptorSet` / `DecorationBinding` 并 `reflection.resourcesBySet[res.set].push_back(res)`。push constant 按 SPIR-V 规范**没有** set/binding decoration，`get_decoration` 落到默认 0 → 被塞进 `set 0` 里、和真实资源撞号。

**影响**：上层按 `set/binding` 找资源时会命中错的条目（比如把 CB 认成 push constant），D3D12 侧生成的根签名参数也会多出一组假资源。编译器本轮已整体重写为 `ShaderCompiler` 组合结构，但**这段反射逻辑原样保留**，缺陷随之保留。

**建议修法**：push constant 走独立类别（`reflection.pushConstants`），只取 `type_id` 的 `declared_struct_size` 和成员偏移，不进 `resourcesBySet`。

---

### P2-1 / P2-2 Vulkan 帧同步只有 1 个 fence

**位置**：`VulKanRHI/Internal/RHICommandListVulKan.h:238`（`VkFence m_inFlightFence`，构造时于 `:186` 创建并带 `SIGNALED` 位）、`RHICommandListVulKan.cpp:187,230,241`

**当前状态：未修复 | 复核 2026-11-12 | 证据 单 fence 成员 `:238`；提交 `:230`（`vkQueueSubmit(..., m_inFlightFence)`）；等待 `:241`（`vkWaitForFences(1, &m_inFlightFence, ...)`）；提交前重置 `:187`**

**现象**：`BeginFrame` 只 `vkWaitForFences(1, &m_inFlightFence, ...)`，`ExecuteCommandLists` 用同一个 fence 做 `vkQueueSubmit` 的完成信号。交换链有 3 张图，`m_RenderFinishedSemaphores` 也按 `imageIndex` 建了 3 个（`:237`，实际在 `ExecuteCommandLists` 里按 `SwapChainBackBufferCount` 惰性创建，见 `RHICommandListVulKan.cpp:191-204`），但 **CPU 侧只有 1 个 fence**，第 2、3 帧无法与第 1 帧重叠。

**P2-2 证据**：`RHICommandListVulKan.cpp:191-204` 在 `SwapChainBackBufferCount` 变化时 `resize` 信号量数组，旧信号量没有 `vkDestroySemaphore` 就被覆盖；信号量按 `:225` 的 `imageIndex` 取用。

**影响**：三缓冲退化成单缓冲（延迟上升、跑不满 GPU）；`RHI_MULTI_BUFFERING=3` 在 Vulkan 路径上等于没生效；窗口来回改尺寸会漏信号量。

**建议修法**：改成 `std::vector<VkFence> m_inFlightFences`（大小 = 后备缓冲数），`BeginFrame` 等 `m_inFlightFences[m_CurrentFrameIndex]`，提交时 signal 同一个，`EndFrame` 里 `(m_CurrentFrameIndex+1) % N`。这与 D3D12 现有的 `m_FrameFenceValues[]` 思路一致。信号量 resize 时先 `vkDestroySemaphore` 旧条目。

---

### P2-3 D3D12 fence 记账时序错位

**位置**：`D3D12RHI/Private/RHICommandListD3D12.cpp:229,240,251`

**当前状态：未修复 | 复核 2026-11-12 | 证据 提交写值 `:229`（`m_FrameFenceValues[m_CurrentFrameIndex] = m_CurrentFenceValue`）；BeginFrame 读槽 `:240`；EndFrame 才换槽号 `:251`（`m_CurrentFrameIndex = m_Requirements.imageIndex`，88c62df 后由 `m_SwapChainInfo.imageIndex` 改名而来）**

**影响**：能跑（因为每帧都覆盖写），但 `m_FrameFenceValues[i]` 的语义变成「i 槽上一次提交的值」，而 `BeginFrame` 读同一个槽——两者错开一帧，一旦以后把 `BeginFrame` 改成更严格的等待策略就会变成偶发 hang。

**建议修法**：把 imageIndex 的获取提前到 `BeginFrame`（`AcquireNextImage` 之后立刻 `m_CurrentFrameIndex = imageIndex`），`ExecuteCommandLists` 里再写本帧的 fence 值。

---

### P2-4 资源创建内部同步等待 GPU

**位置**：`D3D12RHI/Private/RHIResourceD3D12.cpp:261`、`VulKanRHI/Private/RHIResourceVulKan.cpp:202`

**当前状态：未修复 | 复核 2026-11-12 | 证据 D3D12 `:261`（`m_CopyQueue...->WaitForGPU()`）；VK `:202`（`GetBasicCommandQueue(Copy)->WaitForGPU()`）**

两个后端的 `CreateBuffer` 在带 `InitialData` 时，都是「建 staging/upload → 录制拷贝 → 提交 → `WaitForGPU()`」，且这个等待会阻塞主线程。

**影响**：加载期每创建一个大 buffer 就全球串行一次；不能批量上传，也不能和别的加载工作重叠。

**建议修法**：拆两段——`CreateBuffer` 只创建资源并返回一个「上传请求」句柄，真正的拷贝在帧内统一的 upload pass 里批量录进同一个 copy command list，帧末一次性等 fence（staging ring + deferred upload）。

---

### P2-5 Vulkan 无 sub-allocation

**位置**：`VulKanRHI/Private/RHIResourceVulKan.cpp:94`

**当前状态：未修复 | 复核 2026-11-12 | 证据 `:94`（`vkAllocateMemory` 每个 buffer 一次，见 `CreateBufferAndMemory:89-100`）**

**影响**：`vkAllocateMemory` 有设备级上限（常见 4096 左右 `maxMemoryAllocationCount`），大量小 buffer 会直接分配失败；每份分配都按 `memoryType` 对齐，显存浪费明显。D3D12 侧用 `CreateCommittedResource` 也是同构问题，但 D3D12 committed resource 内部有驱动分配器兜底，Vulkan 没有。

**建议修法**：引入按 `memoryTypeIndex` 分桶的线性分配器（每桶一个 `VkDeviceMemory` 大块 + free list），`CreateBuffer` 从桶里切一段偏移，`vkBindBufferMemory(..., offset)`；buffer 销毁时归还 free list。

---

### P2-7 / P2-8 交换链与命令缓冲的生命周期

#### P2-7 交换链重建 —— **部分修复**

**位置**：`VulKanRHI/Private/SwapChainVulkan.cpp:145-156,167-190`、`D3D12RHI/Private/SwapChainD3D12.cpp:153-174`；Present 侧 `RHICommandListVulKan.cpp:270-273`、`RHICommandListD3D12.cpp:262-273`

**当前状态：部分修复 | 复核 2026-11-12 | 缺的一半：Present 返回过期/遮挡时不触发重建**

**已补上的一半**：
- VK：`Resize(width,height)`（`:167-190`）先 `vkDeviceWaitIdle`，清 RTV/backbuffer，销毁旧链后 `VkCreateSwapChain` + 重建 RTV；`AcquireNextImage` 在 `VK_ERROR_OUT_OF_DATE_KHR` 时调 `Resize` 并重新 acquire（`:145-156`）。
- D3D12：`Resize`（`:153-174`）清 RTV/backbuffer 后 `ResizeBuffers`（`:164`）再 `CreateRenderTargetView`；测试在 `WM_SIZE` 里调用（`Tests/TestSwapChain/TestSwapChain.cpp:137-142`、`Tests/TestHelloTriangle/TestHelloTriangle.cpp:341`）。

**仍缺的一半**：
- VK `Present`（`RHICommandListVulKan.cpp:270-273`）对 `VK_ERROR_OUT_OF_DATE_KHR` / `VK_SUBOPTIMAL_KHR` 只 `WarningCapture`，不重建；
- D3D12 `Present`（`RHICommandListD3D12.cpp:262-273`）只识别 `DEVICE_REMOVED/RESET`，对 `DXGI_ERROR_OUT_OF_DATE` / `DXGI_STATUS_OCCLUDED` 等无处理。
- ~~另外 VK `Resize` 重建出的新 backbuffer 在 `VkCreateSwapChain:327` 把 `FirstUseOfSwapChainImage` 复位为 `true`，这一点与 barrier 配合是对的。~~ **2026-12-07 更新**：该标志已随「创建/acquire 时即完成 layout 转换」一起删除。`Resize` 现在只 `vkDeviceWaitIdle` → 重建链与视图 → `VkEnsureTransitionCommandBuffers(图像数)`；转换命令池与 `m_ImageLayoutReadySemaphore` 跟交换链同寿命，不再随 Resize 重建，也不再需要复位任何首帧状态。

**建议修法**：在 `Present` 的返回结果里识别过期/遮挡，走与 `Resize` 相同的重建路径；等 GPU 空闲 → 销毁 RTV 包装（不销毁 swapchain 拥有的 image）→ 建新链 → 重新取 images + 建 view。

#### P2-8 命令缓冲不复用 —— **未修复**

**位置**：`RHICommandListVulKan.cpp:95-103`、`Internal/RHICommandListVulKan.h:62`

**当前状态：未修复 | 复核 2026-11-12 | 证据 `:100`（`commandBufferCount = 1`）、`:103`（`vkAllocateCommandBuffers`）；析构 `:62`（`= default`，不释放）**

`DeviceVulKan::CreateCommandList`（`:86-112`）每次 `vkAllocateCommandBuffers(count=1)`。虽然 `CommandPoolVulKan` 析构（`RHICommandListVulKan.cpp:115-122`）会 `vkDestroyCommandPool` 连带回收，不会真泄漏，但每帧新建的分配开销和 `RESET_COMMAND_BUFFER_BIT` 的代价都白付了。建议按 pool 预分配固定数量 primary buffer 循环使用。

---

### P2-9 ~ P2-19 资源生命周期、并发与边界（补充条目）

- **P2-9 descriptor set 只回收槽位 —— 未修复**：`DescriptorHeapVulKan.cpp:111-116` 只 `Release()` 本地记录并把槽位归还 `m_FreeList`；全后端无 `vkFreeDescriptorSets` / `vkResetDescriptorPool` 调用点（已检索）。**修法**：定期 `vkResetDescriptorPool`（等 GPU 空闲）或改用 `FREE_DESCRIPTOR_SET` 池 + `vkFreeDescriptorSets`。
- **P2-10 Vulkan 关闭顺序 —— 未修复**：`RHIVulKan.cpp:896-899` 先 reset 4 个堆，`:901-903` reset 三个队列，`:915` 才 `vkDeviceWaitIdle`。**修法**：把 `vkDeviceWaitIdle` 提到所有 `reset()` 之前（或先 reset 队列再 reset 堆）。
- **P2-11 D3D12 关闭顺序 —— 未修复**：`RHID3D12.cpp:278-281` 先 reset 堆，`:283-285` reset 队列；队列析构（`RHICommandListD3D12.cpp:203`）才 `WaitForGPU`。**修法**：`Shutdown` 开头对三个队列显式 `WaitForGPU()`，再销毁堆。
- **P2-12 根签名 range 泄漏 —— 未修复**：`RHIRootSignatureD3D12.cpp:45` `new D3D12_DESCRIPTOR_RANGE[count]`，全文件无 `delete[]`。**修法**：`std::vector<D3D12_DESCRIPTOR_RANGE>` 或 `unique_ptr<T[]>`，序列化返回后自动释放（D3D12 序列化是立即拷贝的，不持有指针，可以安全释放）。
- **P2-13 D3D12 Upload 写入范围仍缺**。Readback 的 `Map` 已声明整个逻辑 Buffer 为读取范围，`Unmap` 的空写入范围符合纯读取用法，且成功后直接返回。Upload 的 `Unmap` 仍报告零字节写入。后续应传实际写入范围，或在无法确定范围时使用 API 的整段写入语义。
- **P2-14 Vulkan 非一致性回读已补一条路径**。`CopyBufferRegion` 对 Readback 的复制目标区间记录 `TRANSFER_WRITE → HOST_READ` 屏障。等待复制完成后，`Map` 映射并 invalidate 整个分配，`VK_WHOLE_SIZE` 避免手工计算非一致性原子边界。`TestBufferCopy` 已通过。通用 `CopyResource` 的写入仍要单独验证 host 可见性，因此保留部分修复。
- **P2-15 JobSystem 遗弃任务 —— 未修复**：`JobSystem.cpp:72` 置 `running=false` 后 `:75-79` join；`WorkerLoop:174-196` 的 `while(running)` 使工作线程最多再跑 1 个任务就退出，剩余队列无人消费（本次基线已给 `ExecuteTask:156-172` 补了异常捕获，任务异常不再拖垮线程，但遗弃逻辑未变）。而 `Wait:131-137` 是 `while(counter>0) { TryRunOne(); else yield(); }` → **无限 yield 空转**。**修法**：`Uninstall` 里先 `running=false` 阻止新任务入队，再循环 `TryRunOne()` 排空队列，最后 join。
- **P2-16 ScheduleBatch 持锁调工厂 —— 未修复**：`JobSystem.cpp:103-107` 在 `lock_guard` 作用域内执行 `factory(i)`（`:105`）。**修法**：先在锁外把 `count` 个 `JobFn` 全部生成到局部 vector，再进锁批量 `push` 并一次性 `notify_all`。
- **P2-19 描述符视图无边界检查 —— 未修复（描述已更正）**：`DescriptorHeapD3D12.cpp:46-54` 直接 `m_Descriptors[index]`，未判 `index < Capacity`（同文件 `Free:102`、`GetCPUHandle:24`、`GetAnyDescriptor:172` 有检查）。原条目称"VK 侧 `DescriptorHeapVulKan.cpp:94` 有该检查"不成立——`:94` 在 `Free` 里，VK 的 `GetDescriptorHeapView`（`:119-130`）同样只校验类型、不校验容量。**修法**：两端都补 `if (index >= Capacity) { ThrowErrorMessage(...); return nullptr; }`。

---

### P3 代码卫生 / 构建

- **P3-1 —— 未修复（形态变化）**：`VK_USE_PLATFORM_WIN32_KHR` 定义在 `RHIVulKan.h:12`，而 `:8` 已经 `#include <vulkan/vulkan.h>`；Linux 分支的 `VK_USE_PLATFORM_WAYLAND_KHR`（`:16`）同样在 include 之后。`RHICommandListVulKan.h:4`、`RHIResourceVulKan.h:3`、`DescriptorHeapVulKan.h:3`、`RHIRootSignatureVulKan.h:5`、`RHIPipelineStateVulkan.h:4`、`RHIFormatVulkan.h:4` 仍各自直接 include `<vulkan/vulkan.h>`。现状靠 `:14` / `:18` 显式 include `vulkan_win32.h` / `vulkan_wayland.h` 兜住 `vkCreateWin32SurfaceKHR` / `vkCreateWaylandSurfaceKHR` 声明，所以能编过；但 `vulkan.h` 自身的平台分支（`VK_KHR_win32_surface` 等）没有被启用，换个 TU 顺序仍可能出问题。**建议移到 `VulKanRHI/CMakeLists.txt`**：
  ```cmake
  target_compile_definitions(VulKanRHI PRIVATE VK_USE_PLATFORM_WIN32_KHR VULKANRHI_EXPORTS)
  ```
- **P3-2 —— 未修复**：`CommandListVK_*` 里仍有大量 `if (...) return;` 的静默早退（例 `CommandListVK_RootSignature.cpp:73-74,77,86,95`），同时混用 `ThrowErrorMessage`。静默早退在 release 下永远不报，是这批 P0/P1 能藏这么久的原因。建议统一：debug 下全部走 `ThrowErrorMessage`，release 下至少 `Core::ErrorCapture`。
- **P3-4 —— 未修复**：`TestHelloTriangle.cpp:257-258` `auto graphicsPSO = device->CreateGraphicsPipelineState(graphicsDesc);` 后紧接 `ASSERT_TRUE(graphicsPSO && graphicsPSO->IsValid())`，断言与后端能力耦合，失败时不给可读原因。建议对 `IsValid()` 为 false 的情况单独打一条「后端起不来 + 具体后端」的失败信息。
- **P3-5 —— 未修复**：`Tests/TestSwapChain/TestSwapChain.cpp:17`（`WM_DESTROY` 里 `return 0` 不发 `WM_QUIT`）、`:90`（`while(true)`）、`:100-104`（唯一退出条件是 5 秒超时）。**影响**：用户提前关窗后，循环仍 `AcquireNextImage` 并向已销毁窗口的交换链提交，跑满 5 秒。**修法**：`WM_DESTROY` 里 `PostQuitMessage(0)`，循环里判 `msg.message == WM_QUIT` 立即 break。

---

## 3. 建议修复顺序

> 按 2026-12-05 状态调整。**第 0 步是新增的**：深度链路是当前唯一确定「做不了 3D」的硬阻塞。

0. **打通深度链路（N15 ✅ → N16 → P1-5/P1-16 → P1-7）**。N15（`CreateTexture`）已于 2026-12-07 闭环，**当前第一步是 N16**：没有真实 DSV 就没有可绑的视图，`ClearDepthStencilView` 实现了也无处可用。P1-7 顺带做，因为改 PSO 描述时本来就要动同一段代码。
1. **以当前 Debug 回归结果为基线**。`TestBufferCopy`、`TestHelloTriangle`（双后端）、`TestSwapChain`、`TestShaderCompile` 均已通过。下一步转向描述符链路：**P1-2 → P1-11 → P1-12 → P1-1**（先修「绑错 set」「空纹理槽位」「descriptor type 不匹配」三个硬错误，再决定 root descriptor 的长期方案——推荐先立「Vulkan 只支持 descriptor table + push constant」的约束）。
2. **内存安全（不依赖图形链路，可以现在就修）**：P1-9（CB 对齐后越界读，两后端）、P2-19（两端描述符视图越界）、N9（`CreateBuffer` 的 `BufferDesc&` 形参应收回 `const`）。P3-1 也可独立修复。
3. **P1-10 / P1-18 / P1-19**：push-constant 索引、深度 aspect、反射分类，三个都是「绑定看起来成功但值不对」的隐蔽错误，做多参数/多资源场景前必须修。P1-18 与 N16 的 aspect 判断共用同一个 helper，建议合并处理。
4. **P1-3 / P1-5 / P1-13 / P1-14 / P1-16 / P1-17**：状态描述符与资源类收尾。D3D12 的三个 `Convert*`（原 P1-6）与 `pOffsets`（原 P1-15）已在本轮完成，不在本步范围内。P1-5/P1-16 的 Clear 与 P0-3 的索引缓冲可以合并成一次「小命令补齐」。
5. **P2-1 / P2-2 / P2-3 / P2-15 / P2-16**：同步正确性与并发。P2-15/P2-16 是 JobSystem 的死锁与空转，影响 `SubsystemControl` 退出，建议和第 2 步一起处理。
6. **P2-9 / P2-10 / P2-11 / P2-12 / P2-13 / P2-14 / P2-19**：生命周期、Upload 写入范围与通用回读路径，结合校验层验证。
7. **P2-4 / P2-5 / P2-7 / P2-8 / P3-5**：性能、交换链重建与测试收尾，最后做。P2-7 已具备 `Resize` 路径，剩余 Present 侧过期/遮挡恢复并入本步。

---

## 4. 修复后的验收清单

> 构建和回读结果按当前工作区记录（HEAD `f862722`，2026-12-05）。

- [x] Debug 的 Core、RHI、D3D12RHI、VulKanRHI 与 4 个测试目标已全量重新构建。
- [x] D3D12 和 Vulkan 的 `TestBufferCopy` 均通过，覆盖整段复制和非零源/目标偏移的部分复制，按字节比对回读内容。
- [x] `TestHelloTriangle` 在 D3D12 下出三角形（2026-12-05 实跑通过，且校验层已无 ID 680）。
- [x] `TestHelloTriangle` 在 Vulkan 下出**同样的**三角形（2026-12-04 实跑通过：三顶点渐变连续，本用例是非索引绘制，`IASetIndexBuffer` 为空不影响）
- [ ] Vulkan 整帧循环通过验证层检查（**部分满足**：2026-12-04 实跑时 `vkCmdDraw` 相关 error 已清零；`vkCreateShaderModule` 仍有 2 条 SPIR-V 版本不匹配，见 N14）
- [ ] ASan（`/fsanitize=address`）下创建 1 个 256 对齐的 CB，无越界读告警（**未满足**：P1-9 两后端）
- [ ] 一个 PSO 带 2 个 Constants 参数（同 stageFlags 触发合并），两个常量都读到正确值（**未满足**：P1-10）
- [ ] 纹理 + 采样器用例：两后端采样结果一致，且 VK 侧校验层无 descriptor 相关 error（**未满足**：P1-11 / P1-12 / P1-13）
- [x] 带偏移地绑定顶点缓冲（`pOffsets != 0`）两后端一致（2026-12-05 闭环：`CommandListDX12_InputAssembly.cpp:107,113` 已按偏移构造 `BufferLocation` / `SizeInBytes`）
- [ ] 改窗口尺寸连续 20 次不崩、不出 `OUT_OF_DATE` 死循环（**部分满足**：`Resize` 两侧已具备，Present 侧过期/遮挡恢复仍缺，见 P2-7）
- [x] PSO 的 Blend/Rasterizer/DepthStencil 描述在 D3D12 侧真实生效（2026-12-05 闭环：三个 `Convert*State` 已逐字段实现）
- [x] 矛盾状态配置给出可读报错而非静默修正（2026-12-05 实装 `ValidateDepthStencilState`，实测报错原文含字段名与两条出路）
- [ ] 「关背面剔除 + 开 alpha blend + 开深度测试」用例两后端出图一致（**未满足**：深度资源已可创建（N15 已闭环），但缺真实 DSV（N16）、Clear 空（P1-5/P1-16）；blend 与剔除本身上述已生效）
- [ ] 创建一个深度缓冲并清成 1.0，两端读回一致（**未满足**：N16 / P1-5 / P1-16；N15 已闭环，`TestTextureCreate` 已覆盖「建 D32 纹理 + 状态转换」）
- [x] 纹理资源可由 `Device` 创建且非法描述被拒绝（2026-12-07：`TestTextureCreate` 双后端通过，覆盖 RGBA8 颜色目标与 `D32_FLOAT` 深度目标，5 组非法描述均抛异常）
- [ ] 一张 PSO 带两个 descriptor table（第二个带非零偏移）用例两后端一致（**未满足**：P1-2）
- [ ] 创建 100 个 buffer 的耗时：只发生 1 次 GPU 往返（**未满足**：P2-4）
- [x] `BinaryWriter` / `BinaryReader` 边界检查无加法溢出，`MoveData` 后元数据归零（`BinaryRW.h:79-96,151-158,247,259,286`）
- [ ] `JobSystem::Uninstall` 后队列已排空，无 `Wait` 空转（P2-15）；`ScheduleBatch` 内工厂再 `Schedule` 不死锁（P2-16）（**未满足**：`JobSystem.cpp:70-81,131-137,174-196`）
- [ ] `TestSwapChain` 手动关窗后 1 秒内退出，不跑满 5 秒（**未满足**：P3-5）

---

## 5. 审查范围与假设

**已逐行读（本次复核覆盖）**：
- `RHI`：`RHIInterface.h`、`IRHIModule.h`、`RHICommandList.h`、`RHIResource.h`、`RHIRootSignature.h`、`RHIPipelineState.h`、`Common/RHIDefinitions.h`、`Common/RHITypes.h`、`Common/RHIConfig.h`、`RHILoader.cpp`、`RHIPlatformDetection.cpp`、`RHIShaderCompiler/*`（CompilePipeline / CompilerInstance / SPIRV 反射入口）
- `D3D12RHI`：`RHID3D12.cpp`、`RHICommandListD3D12.cpp`、`SwapChainD3D12.cpp`、`RHIResourceD3D12.cpp/.h`、`RHIRootSignatureD3D12.cpp`、`RHIPipelineStateD3D12.cpp`、`CreateShaderD3D12.cpp`、`ShaderCompilerBackendD3D12.cpp`、`DescriptorHeapD3D12.cpp`、`DescriptorViewD3D12.cpp`、`CommandListDX12_*`（全部 9 个）
- `VulKanRHI`：`RHIVulKan.cpp/.h`、`RHICommandListVulKan.cpp/.h`、`SwapChainVulkan.cpp`、`RHIResourceVulKan.cpp`、`RHIRootSignatureVulKan.cpp/.h`、`RHIPipelineStateVulkan.cpp`、`CreateShaderVulKan.cpp`、`ShaderCompilerBackendVulkan.cpp`、`DescriptorHeapVulKan.cpp/.h`、`DescriptorViewVulKan.cpp`、`CommandListVK_*`（全部 9 个）
- `Core`：`Private/Jobsystem/JobSystem.cpp`、`Public/Utilities/BinaryRW.h`（原 `Public/Tools/Buffer.h`）、`Public/Common/Checker.h`
- `Tests`：`TestHelloTriangle.cpp`、`TestSwapChain.cpp`、`TestShaderCompile.cpp`（目录结构）

**本次（2026-11-12）增量核对**：`88c62df..9959e04` 的全部运行时代码改动逐文件 diff（`git diff --stat` 共 40 余文件，其中 `Core` 的 `BinaryRW.h`/`FileManager.cpp`/`SystemPath.cpp`/`JobSystem.cpp`、`RHI` 的 `RHIDefinitions.h`/`RHIInterface.h`/`CMakeLists.txt`、两端 `RHIVulKan.h`/`SwapChain*`/`DescriptorView*`/`CommandListVK_*`/`CommandListDX12_*` 逐行读过）；`RHILoader.h` 删除后改读 `IRHIModule.h`（`IRHILoader` 的虚析构在 `:55`，`IRHIModule` 在 `:29`）。

**2026-12-05 本轮增量核对**：逐行重读状态相关的全部改动文件——`RHI/Public/Common/RHIDefinitions.h`（新增 5 个状态描述结构）、`RHI/Public/Common/RHITypes.h`（新增 6 个状态枚举 + `RHICompareFunc` 别名）、`RHI/Public/RHIPipelineState.h`（`GraphicsPipelineStateDesc` 改值成员 + `ValidateDepthStencilState`）、`RHI/Public/RHIResource.h`（删 3 个空状态类）、`RHI/Public/RHICommandList.h`（删 2 个 OMSet 接口）、`D3D12RHI/Private/RHIPipelineStateD3D12.cpp`（8 个转换函数）、`VulKanRHI/Private/RHIPipelineStateVulkan.cpp`（5 个 `ToVk*` + 状态填充）、两端 `RHIResource*.h`（删各 3 个状态子类）、两端 `CommandList*_OutputMerger.cpp`、两端 `CommandList*_InputAssembly.cpp`、`RHI/Private/RHIShaderCompiler/*`（编译管线整体重写后的新结构）。
此外为确认 N15/N16 回读了 `RHIInterface.h`（`Device` 的全部创建入口）与两端 `DescriptorView*.cpp` 的 DSV 分支。

**未逐行展开**：`Core` 模块其余部分（日志捕获/断言宏/`SubsystemControl` 实现）、`D3D12RHI/DescriptorViewD3D12.cpp` 的 buffer 分支细节、`SPIRV-Cross` 与 `DirectXShaderCompiler` 第三方、`SingleHeaderInit*` 的初始化聚合、`ThirdParty` 全部。

**假设**：
- **已过时（2026-11-11）**：上述旧审查假设称 `ThirdParty/VulkanSdk` 含完整 SDK；该目录已从仓库移除。当前 Debug/Release 构建都要求用户单独安装 Vulkan SDK，Debug 运行还要求可用的 `VK_LAYER_KHRONOS_validation`。
- 历史复核（`9959e04`）记录了当时的 Debug 产物。本轮以重新构建和实际运行 `TestBufferCopy` 为依据，整帧行为仍按源码标注。
- 附录 A 的旧文档条目判定标准是「回源码逐条核对」，只判断缺陷是否成立，不评价旧文档的分级与措辞。

**近期已补能力（提交 8d0c383、46dbaf6、18bd47d、c410bb0，本次复核确认）**：`TextureVulKan::GetSize()` / `TextureD3D12::GetSize()` 已接入 `GetTextureSizeInBytes`（`RHIResourceVulKan.cpp:323-326`、`RHIResourceD3D12.cpp:289-292`、`RHIDefinitions.h:101-149`）；`R8_SRGB` 按 1 字节处理（`RHITypes.h:280-281`）。旧清单 48 条中无直接对应条目，此处记录为已补齐的语义能力。

**2026-11-12 新增已补能力（提交 `4588c20` / `9959e04`）**：① `DeviceD3D12::Shutdown` 从 `protected` 移入 `public`（`RHID3D12.h:39-46`），与 `DeviceVulKan` 对齐；② `Core` 的 `SafeCast` 随 `Check.h` → `Checker.h` 迁移（`Checker.h:38-57`），语义不变；③ `SwapChainDesc` 用 `NativeWindowHandle`（`uint64_t hwnd; uint64_t hinstance;`）取代 `void* WindowHandleRef`（`RHIDefinitions.h:17-20,25-31`），两个测试同步改用 `windowHandle.hwnd/hinstance`；④ `Tests/.../Test.h` 更名为 `TestFramework.h`。

---

## 附录 A：旧缺陷文档《代码缺陷.md》28 条核对结果

判定口径：**属实且新增** = 本文此前未覆盖、回源码确认成立；**已覆盖** = 与本文某条为同一缺陷；**需更正** = 旧文档描述与实际代码不符。「现状（2026-11-12）」列逐条回 HEAD `9959e04` 复核。

| 旧编号 | 旧文档要点 | 判定 | 对应本文 | 现状（2026-11-12） |
|---|---|---|---|---|
| 1 | 任务系统卸载时会遗弃排队任务 | 属实且新增（「永久阻塞」应表述为 `Wait` 空转） | P2-15 | 未修复：`JobSystem.cpp:70-81` 仍置位后 join，剩余队列不清空；`Wait:131-137` 仍 yield 空转 |
| 3 | Vulkan 多个图形命令接口为空操作 | **描述有误**：`ClearRenderTargetView` 已实现 | P1-5 | 2026-12-05：`OMSetBlendState` / `OMSetDepthStencilState` 已从接口删除（原 P1-4/P1-8 闭环）；2026-12-06：`OMSetRenderTargets` 亦已删除，本条现只剩 `ClearDepthStencilView`（`CommandListVK_Clear.cpp:37-38`）为空 |
| 4 | Vulkan 纹理/采样器描述符没有创建实际资源视图 | 属实且新增（采样器 `nullptr` 部分已覆盖） | P1-11（新增） + P1-3 | 未修复：`DescriptorViewVulKan.cpp:90-108` 仍只 `Allocate()`；`RHIResourceVulKan.cpp:112` 仍返回 `nullptr` |
| 5 | Vulkan 描述符表绑定忽略调用方指定的表位置 | 已覆盖 | P1-2 | 未修复：`CommandListVK_RootSignature.cpp:94,198` 仍写死 `{Standard,0}`，偏移被丢弃 |
| 6 | Vulkan push-constant 合并后仍用旧索引 | 属实且新增 | P1-10 | 未修复：`RHIRootSignatureVulKan.cpp:327,342` 与消费端 `:149,:253` 仍用合并前下标 |
| 7 | Vulkan 常量缓冲区初始化越界读调用方数据 | 属实且新增，**且 D3D12 侧同源**（旧文档只提 Vulkan） | P1-9 | 未修复：VK `:126,144`、D3D12 `:177,186` 仍用对齐后尺寸 `memcpy` |
| 8 | Vulkan Buffer SRV 描述符类型与用途不匹配 | 属实且新增 | P1-12 | 未修复：usage `RHIResourceVulKan.cpp:37-38` 无 `STORAGE_BUFFER_BIT`，写入 `DescriptorHeapVulKan.cpp:275` 仍 `STORAGE_BUFFER` |
| 9 | Vulkan 关闭先销毁描述符池后 `vkDeviceWaitIdle` | 属实且新增 | P2-10 | 未修复：`RHIVulKan.cpp:896-903` 先 reset 堆/队列，`:915` 才 wait idle |
| 10 | 释放槽位但不释放 descriptor set，最终耗尽池 | 属实且新增 | P2-9 | 未修复：`DescriptorHeapVulKan.cpp:111-116` 仍只清本地记录，无 `vkFreeDescriptorSets`/`vkResetDescriptorPool` |
| 11 | D3D12 关闭在 GPU 完成前销毁描述符堆 | 属实且新增 | P2-11 | 未修复：`RHID3D12.cpp:278-285` 先 reset 堆/队列，队列析构 `RHICommandListD3D12.cpp:203` 才 wait |
| 12 | D3D12 纹理描述符返回错误类型的句柄 | 属实且新增 | P1-13 | 未修复：`DescriptorViewD3D12.cpp:91-99` 仍从 sampler 堆分配 |
| 13 | D3D12 `CopyResource` 错误转换为 Buffer | 属实且新增 | P1-14 | 未修复：`CommandListDX12_Resource.cpp:9-10` 仍 `static_cast` 无类型校验 |
| 14 | 批量任务工厂持锁时调用用户代码 | 属实且新增 | P2-16 | 未修复：`JobSystem.cpp:103-107` 仍持锁调 `factory(i)`（`:105`） |
| 18 | D3D12 深度/模板清除与输出合并状态为空操作 | 属实且新增（OM 部分已覆盖） | P1-16 | 2026-12-05：OM 部分（原 P1-8）随接口删除而闭环；`ClearDepthStencilView` 仍空，`CommandListDX12_Clear.cpp:15-17` |
| 19 | D3D12 顶点缓冲绑定忽略输入偏移 | 属实且新增 | P1-15 | **已闭环（2026-12-05）**：`CommandListDX12_InputAssembly.cpp:107` 读 `pOffsets[i]`，`:113` 按偏移收窄 `SizeInBytes` |
| 20 | D3D12 描述符视图缺少索引边界检查 | 属实且新增 | P2-19 | 未修复：`DescriptorHeapD3D12.cpp:46-54` 仍无 `index < Capacity` 检查；VK 侧 `DescriptorHeapVulKan.cpp:119-130` 同样缺 |
| 21 | D3D12 根签名描述符范围数组泄漏 | 属实且新增 | P2-12 | 未修复：`RHIRootSignatureD3D12.cpp:45` 仍 `new[]`，无 `delete[]` |
| 22 | D3D12 `Unmap` 报告写入范围为空 | 属实且新增（按堆类型区分） | P2-13 | Upload 写入范围尚未处理。Readback 纯读取路径已通过回归 |
| 23 | D3D12 CB 对齐只检查完全相等的标志 | 属实且新增 | P1-17 | 未修复：`RHIResourceD3D12.cpp:174` 仍用 `==` 比较 |
| 24 | Vulkan Readback 映射未处理非一致性内存失效 | 属实且新增 | P2-14 | 2026-11-12 未修复。当前 `CopyBufferRegion → Map` 已补屏障和 invalidate，其他写入入口待复核 |
| 25 | Vulkan 深度屏障为无模板格式带 stencil aspect | 属实且新增 | P1-18 | 未修复：`CommandListVK_ResourceBarrier.cpp:95-103` 仍无条件带 stencil；格式感知 helper 在 `CommandListVK_Resource.cpp:8-21` 未被复用 |
| 26 | SPIR-V 反射把 push constant 当普通 descriptor | 属实且新增 | P1-19 | 未修复：`RHISPIRVGenerationReflection.cpp:163-164,170` 仍读 set/binding 并入 `resourcesBySet` |
| 27 | 编译器 Begin/End 在 Release 下空指针 | 属实且新增 | P1-20 | **已闭环（2026-12-05）**：编译状态机整体重写，`BeginCompiler`/`EndCompiler` 已不存在，全项目 grep `controller` 零命中 |
| 28 | 交换链测试关窗后仍继续提交渲染 | 属实且新增 | P3-5 | 未修复：`TestSwapChain.cpp:17,90,100-104` 仍无 `WM_QUIT`、靠 5 秒超时退出 |

> 合计：旧文档 28 条中 4 条（第 2、15、16、17 条）已移出清单；剩余条目中 **2 条已于 2026-12-05 闭环**（第 19、27 条），**20 条属实且为本文遗漏项**、**1 条与本文重复**（第 5 条）、**1 条描述错误**（第 3 条）。

---

## 新增（未编号，复核于 2026-11-05；2026-11-12 录入 N9~N12；2026-12-04 录入 N13~N14；2026-12-05 录入 N15~N16）

> 以下为 48 条之外新发现、暂不分配 P0~P3 编号的问题。N1~N5 的证据为 HEAD `18d30c2` 静态代码位置；N7~N8 为 HEAD `88c62df`；N9~N12 为 HEAD `9959e04`；N13~N14 为 HEAD `07fa867`；N15~N16 为 HEAD `f862722`。编号空缺保留不重排，空缺号即已移出条目。

- **N1 每描述符一条 `VkDescriptorSetLayout` 泄漏**：`DescriptorHeapVulKan.cpp:170-213`（`AllocateDescriptorSet`）为每个描述符新建一条 1-binding 的 `VkDescriptorSetLayout`（`:180,182,191`），存入 `binding.layout`；`Free`（`:111-116`）只 `Release()` 绑定，堆析构（`:50-56`）只 `vkDestroyDescriptorPool`，**这条 layout 从不销毁**（`:112` 还留着 `// TODO: Release the descriptor set layout as well.`）。对照：根签名的 layout 在 `RHIRootSignatureVulKan.cpp:382` 有 `vkDestroyDescriptorSetLayout`，堆内这条没有。长期反复分配/释放会持续泄漏 descriptor set layout。
- **N2 计算管线局部 `VkPipelineLayoutCreateInfo` 死代码**：`RHIPipelineStateVulkan.cpp:210-213` 构造了 `layoutInfo`（`setLayoutCount=0`、`pushConstantRangeCount=0`，两处 TODO），但 `:224` 实际传给 `vkCreateComputePipelines` 的是 `rootSig->GetPipelineLayout()`；局部 `layoutInfo` 从未被使用。易误读为「计算管线用了独立 layout」。
- **N3 Vulkan buffer GPU 虚拟地址恒为 0**：`RHIResourceVulKan.cpp` 的 `BufferVulKan::GetGPUVirtualAddress()` 直接 `return 0`。Vulkan root CBV/SRV/UAV 按 GPU 地址取值的路径（P1-1）即便补实现，也缺少可用的地址来源；需明确 RHI 层在 VK 侧只支持 descriptor table。
- **N5 测试按 `ImageIndex` 索引命令列表，缺边界保护**：`Tests/TestSwapChain/TestSwapChain.cpp:107,108,112` 用 `ImageIndex` 直接索引 `cmdPools[ImageIndex]` / `cmdLists[ImageIndex]`（`:107`、`:108`、`:112`），未校验 `ImageIndex < RHI_MULTI_BUFFERING`；`AcquireNextImage` 返回 `UINT32_MAX`（失败，见 `SwapChainVulkan.cpp:160`）时会越界。`TestHelloTriangle` 同构用法（`:283,286`）需一并检查。
- **N7 `SetGraphicsQueueRequirements` 未判空即解引用**：两端实现的第一句都是 `if(Info->GetType() != RHIType::<X>)`（`RHICommandListD3D12.cpp:291`、`RHICommandListVulKan.cpp:291`），`Info == nullptr` 会直接崩在虚调用上；而紧接着的 `SafeCast` 结果判空（`:296-300`）说明作者本意是要判空的，只是判空位置排在了解引用之后。当前两个测试传的都是 `GQSCInfo.get()`（非空），所以尚未暴露；但接口收的是裸指针，调用方传空完全可能。修法：入口先 `if (!Info) { ThrowErrorMessage(...); return; }`。**顺带一提**：`SafeCast` 本身在 Release 下退化为 `static_cast`（`Core/Public/Common/Checker.h:38-57`，只有 `_DEBUG` 才 `dynamic_cast` + assert），不做运行时校验；这条路径靠前置的 `GetType()` 比对兜住了类型，但一旦某后端 `GetType()` 返回值和派生结构对不上（比如复制粘贴忘了改），Release 下不会报错、只会按错位的字段读写。
- **N8 每帧一次堆分配取交接信息**：`GetGraphicsQueueRequirements()` 每次调用都 `std::make_unique` 一个新对象（`SwapChainVulkan.cpp:214`、`SwapChainD3D12.cpp:196`），而两个测试在**帧循环里**每帧调一次（`TestHelloTriangle.cpp:285`、`TestSwapChain.cpp:109`），随后 `SetGraphicsQueueRequirements` 又整份拷贝一次（`RHICommandListD3D12.cpp:303`、`RHICommandListVulKan.cpp:303`）。一帧一次 `new`/`delete` 不至于压垮 60fps，但整个流程是纯冗余：结构只有 5 个字段，生命周期就是本帧。修法二选一——接口改成 `void GetGraphicsQueueRequirements(GraphicsQueueRequirements& Out)` 由调用方栈上持有；或让 `SetGraphicsQueueRequirements` 收 `const GraphicsQueueRequirements&` 直接读，后者还能彻底去掉跨基类指针的所有权转移。

**2026-11-12 复核追加**：N1~N3、N5、N7、N8 仍在，行号随 Core/接口重构漂移（上面已回读）。本次新发现 4 条，记为 N9~N12：

- **N9 `CreateBuffer` 形参放宽为 `BufferDesc&`，后端就地改写调用方对象**：`RHIInterface.h:112`（`virtual RHIBuffer* CreateBuffer(BufferDesc& desc) = 0;`）——本次基线由 `const BufferDesc&` 放宽而来。两端都利用了这个"便利"：VK `RHIResourceVulKan.cpp:126`、D3D12 `RHIResourceD3D12.cpp:177` 把 `desc.SizeInBytes` 对齐到 256 并写回。后果是调用方手里的 desc 被静默改大，同一个 desc 再用于建 CBV / 复用给下一个 buffer 时尺寸已不是原值；且 `const` 语义丢失，调用方无法传临时对象。建议改回 `const BufferDesc&`，后端内部拷贝一份再对齐；如确需回传，显式加 `BufferDesc& Out` 参数。
- **N10 Vulkan 侧 `GetDescriptorHeapView` 同样缺容量检查**：`DescriptorHeapVulKan.cpp:119-130` 只校验 `handle.GetType()` 与堆类型，`index` 直接用于 `m_Descriptors[index]`（`:127`）。原 P2-19 把 VK 当作"已做检查的对照组"，实际两端同缺陷；补检查时不要只改 D3D12。
- **N11 `ShaderResourceViewVulKan::GetGPUVirtualAddress` 返回句柄而非地址**：`RHIResourceVulKan.cpp:228-232` 对纹理返回 `(uint64_t)m_ImageView`、对 buffer 返回 `m_Offset`。Vulkan 没有"buffer GPU 虚拟地址"这个公共概念（需 `VK_KHR_buffer_device_address`），把 `VkImageView` 句柄塞进 `uint64_t` 地址字段会让调用方以为拿到了可用的 GPU 地址。与 N3 同族，但更隐蔽：非零值看起来"有效"。建议 VK 侧该函数统一返回 0 并在 debug 下警告，或直接断言"VK 不支持 root descriptor 地址路径"。
- **N12 Wayland 分支复用 Windows 字段名，语义耦合**：`RHIVulKan.cpp:876-882` 把 `NativeWindowHandle::hwnd` 当 `wl_surface*`、`hinstance` 当 `wl_display*` 传给 `vkCreateWaylandSurfaceKHR`。结构字段名仍是 Windows 语义，跨平台调用方极易传错；且 `VK_USE_PLATFORM_WAYLAND_KHR` 也定义在 include 之后（P3-1）。建议 `NativeWindowHandle` 增加平台无关的 `Display` / `Surface` 别名（union 或访问器），或在 Wayland 路径加编译期断言。

**2026-12-04 复核追加**：核对 `f5efc85`~`07fa867` 共 13 个提交，新发现 2 条，记为 N13~N14。

- **N13 交换链 RHI 格式与真实 `VkFormat` 靠两个写死常量对齐**：`SwapChainVulkan.cpp:13` 用 `VK_FORMAT_B8G8R8A8_SRGB`，`:15` 的 `SwapChainFormat_RHI` 原先写成 `R8G8B8A8_SRGB`，于是 PSO 的 `VkPipelineRenderingCreateInfo::pColorAttachmentFormats[0]`（RGBA）与动态渲染附件的 imageView 格式（BGRA）不一致，校验层每帧报 `VUID-vkCmdDraw-dynamicRenderingUnusedAttachments-08910`。`07fa867` 已把 `:15` 改正为 `B8G8R8A8_SRGB`，2026-12-04 实测该错误清零、画面颜色不变（B/R 顺序只影响内存排布，不影响像素值）。
  **缺陷本体未修**：`SwapChainFormat_RHI` 仍是匿名命名空间里的可变全局，与 `ChooseSwapSurfaceFormat`（`:403-422`）**实际选中**的 `VkFormat` 没有任何绑定；一旦走到 `:421` 的 `return availableFormats[0]` 兜底（例如某驱动只给 `B8G8R8A8_UNORM`），image 与 PSO 会再次静默错位，且这次连 sRGB 编解码都会丢（画面偏暗，属肉眼可见）。
  **建议**：把选中的 `VkSurfaceFormatKHR` 落成成员，新增 `ToRHITextureFormat(VkFormat)` 反查（当前 `RHIFormatVulkan.h` 只有单向 `ToVkFormat`），让 `GetRenderTargetFormat()`（`:199-203`）、back buffer 的 `TextureDesc::Format`（`:316`）、RTV 的 `viewInfo.format`（`:355`）同源；三个常量改 `constexpr`，`SwapChainFormat_RHI` 直接删除。
- **N14 SPIR-V 目标环境与实例 API 版本不一致**：`RHIVulKan.cpp:502` 声明 `appInfo.apiVersion = VK_API_VERSION_1_2`，而 DXC 默认产 SPIR-V 1.6，校验层在 `vkCreateShaderModule` 报 `Invalid SPIR-V binary version 1.6 for target environment SPIR-V 1.5 (under Vulkan 1.2 semantics)`，VS/PS 各一条。驱动（AMD，apiVersion 1.4.349）实际接受，故能出图，但换到严格实现就可能创建失败。
  **两条出路**：① 保持 1.2 语义 → 给 DXC 加 `-fspv-target-env=vulkan1.2`，让它吐 SPIR-V 1.5；② 把 `appInfo.apiVersion` 提到 1.3，并把特性请求从 `VkPhysicalDeviceExtendedDynamicStateFeaturesEXT` / `VkPhysicalDeviceDynamicRenderingFeaturesKHR` 换成 `VkPhysicalDeviceVulkan13Features`（`extendedDynamicState` / `dynamicRendering` 在 1.3 是核心特性）。
  选 ② 附带收益：EDS 从「可选扩展」变成「1.3 核心强制」，`CommandListVK_InputAssembly.cpp:40-46` 那类「扩展不存在就放弃拓扑」的降级分支可以退役。

**2026-12-04 已补能力**：① `b50897b` 把渲染目标数与顶点缓冲槽上限统一为公共常量（`MAX_RENDER_TARGETS` / `MAX_VERTEX_BUFFER_SLOTS`），`RHIPipelineStateVulkan.cpp` 与 `CommandListVK_InputAssembly.cpp` 不再各自写魔数；② `0c73e9b` 给 `IASetVertexBuffers` 补了参数校验与 `WarningCapture`；③ `ef1b8cb` / `0700394` 把「需要 dynamic rendering **且** 需要 EDS」的判断从 `&&` 改为 `||`，避免只有 dynamic rendering 的设备被放行后无条件声明 `*_EXT` 入口点。

**2026-12-05 复核追加**：核对 `cbd4aa5`~`f862722` 三个提交（固定功能状态值语义化），新发现 2 条，记为 N15~N16。这一轮的改动本身是收敛（删接口、删空类），但把「深度链路整条不通」暴露得更清楚。

- **N15 `Device` 没有纹理创建入口，深度缓冲无法创建** —— **已于 2026-12-07 闭环，见[附录 D](#附录-d2026-12-07-纹理创建落地)**
- **N16 `CreateDSVHeapDescriptorView` 两端都只占槽，不创建真正的视图**
  `D3D12RHI/Private/DescriptorViewD3D12.cpp:121-129` 与 `VulKanRHI/Private/DescriptorViewVulKan.cpp:120-128` 的实现都只是 `return m_pDSVHeap->Allocate();`——与 P1-11（纹理 SRV）、P1-13（D3D12 纹理描述符）完全同构的缺陷，只是发生在 DSV 上。
  后果：即使解决了 N15 造出深度纹理，拿到的 DSV 句柄里也没有 `D3D12_CPU_DESCRIPTOR_HANDLE` 指向真实描述符、没有 `VkImageView`，经 `BeginRendering` 绑上去等于没绑。D3D12 会重新触发校验层 ID 680（声明的深度格式与实际绑定的 DSV 不一致），Vulkan 会直接丢弃深度附件。
  **修法**：D3D12 走 `CreateDepthStencilView(texture->GetResource(), &dsvDesc, cpuHandle)`，`dsvDesc.Format` 取纹理格式，`ViewDimension` 按 array/cube 决定；Vulkan 建 `VkImageView`（`aspectMask` 按格式选 `DEPTH_BIT` 或 `DEPTH_BIT|STENCIL_BIT`，与 P1-18 共用同一个 helper）并让 `GetImageView()` 返回它。

---

## 附录 B：2026-12-05 本轮闭环

本轮闭环 5 条。它们不是「修好了空函数」，而是**接口本身被删除或重写**，所以原条目不再适用。

| 编号 | 原问题 | 闭环方式 | 证据 |
|---|---|---|---|
| P1-4 | `OMSetBlendState` / `OMSetDepthStencilState` 在 Vulkan 侧为空 | 该组接口从公共层**整体删除**。D3D12 无命令级完整状态切换能力，保留即等于承诺一个只有单后端能兑现的接口 | `RHICommandList.h` 无这两个方法；`CommandListVK_OutputMerger.cpp`、`CommandListDX12_OutputMerger.cpp` 当时只剩 `OMSetRenderTargets` 与 `OMSetBlendFactor`/`OMSetStencilRef`（`OMSetRenderTargets` 已于 2026-12-06 删除） |
| P1-6 | D3D12 的 `ConvertBlendState` / `ConvertRasterizerState` / `ConvertDepthStencilState` 是 `// TODO` 空壳 | 逐字段实现，枚举全部用 `switch` 显式映射（不用 `static_cast`，因两端数值顺序不同）；另补 8 个辅助转换函数 | `RHIPipelineStateD3D12.cpp`（转换函数 + `Initialize` 首行 `ValidateDepthStencilState`） |
| P1-8 | `OMSetBlendState` / `OMSetDepthStencilState` 在 D3D12 侧为空 | 同 P1-4，接口删除 | 同上 |
| P1-15 | D3D12 `IASetVertexBuffers` 忽略 `pOffsets` | 已按偏移构造 `BufferLocation` 与 `SizeInBytes` | `CommandListDX12_InputAssembly.cpp:107`（读 `pOffsets[i]`）、`:113`（`SizeInBytes = totalSize - offset`） |
| P1-20 | `BeginCompiler`/`EndCompiler` 在 Release 下解引用 `controller` | 整个状态机已删除。`RHICompilePipeline.cpp` 改为 `ShaderCompiler::BuildShaderArtifacts`，全项目 grep `controller` / `BeginCompiler` 零命中 | `RHI/Private/RHIShaderCompiler/*` 现为「单入口 + 组合」（`CompilerContext` + `DxcCompiler` + `SPIRVReflector`） |

**同时闭环的三处设计问题**（原本未单列编号，记录以便追溯）：

- 删 `RHIRasterizerState` / `RHIBlendState` / `RHIDepthStencilState` 三个零字段空类，及两端共 6 个空子类——它们永远只能是 `nullptr`；
- `RasterizerStateDesc` 从 12 字段砍到 7 字段，删掉 5 个「只有单后端能兑现」的字段（`ScissorEnable`、`LineWidth`、`MultisampleEnable`、`AntialiasedLineEnable`、`DepthBiasEnable`）；
- 删除 `ResolveDepthStencilState`，改为 `ValidateDepthStencilState`：矛盾配置抛异常并点名字段，不再静默把调用方的配置改成「能跑」的样子。

**回归结果**（HEAD `f862722`，Debug 全量）：`TestHelloTriangle` Vulkan + D3D12 双通过、`TestSwapChain` 2/2、`TestBufferCopy` 1/1、`TestShaderCompile` 通过；D3D12 校验层 ID 680 消失。

---

## 附录 C：2026-12-06 显式渲染范围落地

新增公共接口 `BeginRendering / EndRendering`（详见[接口调整方案](MagicRHI-接口调整方案.md) §2.2、§11.5），并顺带闭环一条。

### C.1 闭环条目

| 编号 | 原问题 | 闭环方式 | 证据 |
|---|---|---|---|
| P2-6 | `EndDynamicRendering` 不清 `m_CurrentRenderTargets`，二次 `OMSetRenderTargets` 后 `ClearRenderTargetView` 的附件索引指向旧 RTV | 附件缓存改为跟随 scope 生命周期：`EndRendering` 内 `m_CurrentRenderTargets.clear()` + `m_CurrentRenderArea = {}`；`BeginRendering` 也先 clear 再填入 | `CommandListVK_OutputMerger.cpp`（`EndRendering` 尾部、`BeginRendering` 缓存段） |

### C.2 契约收紧（行为变化，需注意）

- **Rendering 内不再允许 ResourceBarrier**：两端 `ResourceBarrier` 入口都是 `ThrowIf(m_InProgressRendering, "ResourceBarrier cannot be recorded inside a rendering scope; call EndRendering first")`。Vulkan 原先「遇 barrier 自动结束 scope」的兜底已删除——它会让调用方以为还是一个 scope。D3D12 技术上一直接受，这里也一并拦下，否则同一份代码只在 D3D12 能跑。
- **`BeginRendering` 不做隐式修复**：scope 已开、附件为空、`NumColorAttachments` 越界、有深度加载/存储操作但 `pView` 为空、`HasStencil=false` 却带模板操作、`RenderArea` 超出附件尺寸——全部抛异常并点名字段。
- **`OMSetRenderTargets` 已彻底删除**（同日收尾）：它曾是唯一一个两端语义都不同的绑定入口——D3D12 只设状态、Vulkan 隐式开 pass。删除后 D3D12 在 `BeginRendering` 内直接收集 `D3D12_CPU_DESCRIPTOR_HANDLE` 并调原生 `OMSetRenderTargets`，Vulkan 侧不再有第二条隐式路径；全仓库无调用方（测试已先行迁移）。

### C.3 测试迁移

`TestHelloTriangle` 与 `TestSwapChain` 都从 `OMSetRenderTargets + ClearRenderTargetView` 改为 `BeginRendering(LoadOp::Clear) → Draw → EndRendering`，迁移完成后旧入口即被删除。回归（含删除 `OMSetRenderTargets` 后的全量重跑）：`TestHelloTriangle` Vulkan Passed / D3D12 Passed，`TestSwapChain` 2/2，`TestBufferCopy` 1/1，校验层无新增 error。

### C.4 仍然缺的（与深度链路相关）

- `RHIRenderingDesc` 不带附件格式，因此无法校验「PSO 的 `RenderTargetFormats` / `DepthStencilFormat` 与当前附件是否匹配」——这条验收项仍未满足；
- 深度附件虽然已经能进描述，但**没有可用的深度资源**（N15）、**没有真实 DSV**（N16），`LoadOp::Clear` 落在深度上仍会触发 D3D12 的 ID 680 一类问题；
- `ClearDepthStencilView` / `IASetIndexBuffer` 两端仍为空（P1-5 / P1-16 / P0-3），只是不再阻塞清屏——清屏已由 `LoadOp::Clear` 覆盖。

### C.5 视图补齐尺寸（同日追加）

原来只有 Vulkan 的视图私存了宽高，公共基类 `RHIRenderTargetView` / `RHIDepthStencilView` 完全没有尺寸，D3D12 的视图只有一个 CPU 句柄。后果是「RT 尺寸一致」「深度尺寸匹配」「RenderArea 是否越界」这三条校验只有 Vulkan 能算，D3D12 侧只能放行。

现在宽高提到公共基类（构造即必填，没有无尺寸的视图可造），两端从 `TextureDesc` 填入；D3D12 的 `BeginRendering` 因此也能做与 Vulkan 完全相同的三项校验。`RHIRenderingDesc` 仍然不带格式，格式匹配校验依旧缺（见上）。

---

## 附录 D：2026-12-07 纹理创建落地

`Device::CreateTexture` 两端落地（方案细节见[接口调整方案](MagicRHI-接口调整方案.md) §11.7），闭环 N15，顺带把 P1-18 修了一半，并发现一条新的 Vulkan 同步缺陷。

### D.1 闭环条目

| 编号 | 原问题 | 闭环方式 | 证据 |
|---|---|---|---|
| N15 | `Device` 没有纹理创建入口，纹理只能来自交换链后缓冲 | 新增 `CreateTexture(const TextureDesc&)` / `DeleteTexture(std::shared_ptr<RHITexture>&)`；`TextureDesc` 补 `Usage`、`InitialState`；D3D12 走 `CreateCommittedResource(DEFAULT)`，Vulkan 走 `vkCreateImage` + 显存绑定 | `RHIInterface.h`、`RHIDefinitions.h`、`RHITypes.h`、`RHIResourceD3D12.cpp`、`RHIResourceVulKan.cpp` |

范围限制（不是缺陷，是这一轮明确不做）：**只建资源、不建任何视图**。RTV/DSV/SRV/UAV 仍走原有入口，RTV/DSV 的占槽问题（N16）原样保留。

### D.2 契约（行为变化，需注意）

- **`Usage` 与 `InitialState` 由调用方显式给**，后端不猜。`Usage` 为空、`RenderTarget` 与 `DepthStencil` 并存、格式与用途不符（深度格式当 RT / 颜色格式当 DS / 深度格式要 UAV / 压缩格式做附件）、`MipLevels` 超上限、`SampleCount` 非 2 的幂、3D 或 MSAA 纹理做附件、`InitialState` 与 `Usage` 不一致——全部抛异常并点名字段，不做静默修正。
- **初始 layout 在创建时就转换好，`ResourceBarrier` 没有首帧特判**：`vkCreateImage` 只能给 `UNDEFINED`，所以 `CreateTexture` 在 bound memory 之后立刻录一次 `UNDEFINED → InitialState` 的 barrier 并提交（D3D12 则把 `InitialState` 直接交给 `CreateCommittedResource`，两端对同一份描述的语义一致）。因此 `TextureVulKan` 的 `IsLayoutInitialized` / `FirstUseOfSwapChainImage` 与 barrier 里的 `isFirstUse` 分支全部删除——调用方声明的 before 就是真相。
- **交换链后缓冲改在 acquire 之后转换**：展示图像只在 acquire..present 之间可用，创建时转换会被校验层直接拒绝（实测报 `VUID-VkSwapchainKHR` 相关错误并卡死）。现在 `AcquireNextImage` 成功后单独提交一次 `UNDEFINED → PRESENT_SRC_KHR`，并引入 `m_ImageLayoutReadySemaphore`：转换提交等 acquire 信号量、帧提交等转换信号量，避免同一个二进制信号量被等两次。
- **`DeleteTexture` 只释放资源**：`RHITexture` 还没有 bindless 句柄字段，没有描述符槽需要归还；等纹理 SRV 真正落地后再按 buffer 的做法补。

### D.3 新发现

- **N17 Vulkan 图形队列在无交换链时提交空信号量会挂死**（本轮已修）：`GraphicsCommandQueueVulKan::ExecuteCommandLists` 原先无条件 `waitSemaphoreCount = 1`（image-available）与 `signalSemaphoreCount = 1`（`m_RenderFinishedSemaphores[imageIndex]`）。没有交换链时前者是 `VK_NULL_HANDLE`、后者是空 vector 越界，`vkQueueSubmit` 不返回错误而是永久挂起——任何「不开窗、只录 barrier」的测试或离屏工作都会卡死。现在按 `SwapChain` / `Semaphore` / `imageIndex < size` 三者判定，无交换链时两个计数都为 0。
- **P1-18 修复一半**：aspect 判断已抽成 `Internal/VulkanStateConversion.h` 的 `GetImageAspectMask(RHITextureFormat)`，barrier 与创建/acquire 转换共用；剩下的 `VkImageView` 创建（N16）必须复用同一个函数，否则 aspect 会在视图上再错一次。

### D.4 验证

新增 `TestTextureCreate`（`Tests/TestTextureCreate`，构建目标同目录）：256×256 RGBA8（`ShaderResource|RenderTarget|CopySource`，`InitialState=RenderTarget`）与 256×256 `D32_FLOAT`（`DepthStencil|ShaderResource`，`InitialState=DepthWrite`）各建一次，断言宽高/格式/字节数，并在同一命令列表里做 `RenderTarget→PixelShaderResource`、`DepthWrite→DepthRead` 两次转换后 `WaitForGPU`（同时验证 Vulkan 首次 layout 与深度 aspect），再用 5 组非法描述断言抛异常，最后 `DeleteTexture` 并断言指针被清空。

```text
生成：Debug 全量通过
TestTextureCreate：D3D12 Passed、Vulkan Passed
回归：TestHelloTriangle 2/2、TestSwapChain 2/2、TestBufferCopy 1/1、TestShaderCompile Passed
```

### D.5 仍然缺的

- **N16**：`CreateRTVHeapDescriptorView` / `CreateDSVHeapDescriptorView` 仍是 `Allocate()` 后返回，手里有纹理也绑不上；
- `ClearDepthStencilView` 两端仍空（P1-5 / P1-16）；
- D3D12 的纹理 SRV 仍从 sampler 堆分配（P1-11 / P1-13 家族）；
- `RHIRenderingDesc` 不带附件格式，PSO 与附件的格式匹配仍无法校验。

