# Magic-RHI 问题清单（D3D12 / Vulkan 双后端）

> 基线：HEAD `e4ea548`，`VERSION` 0.18.2.2。
> 口径：**只列未解决的问题**。修好的直接删掉，不写"已修复"、不保留闭环记录；编号空缺即已移除，不重排。
> 定位到**文件 + 函数**，不写行号——行号每次改动都会漂，函数名不会。

---

## 0. 一句话结论

接口按 D3D12 语义建模：**D3D12 后端是透传方，Vulkan 后端是翻译方**。固定功能状态已是值语义（`RHIDefinitions.h` 描述结构 + 两端逐字段转换 + `ValidateDepthStencilState` 抛异常）。

当前最硬的阻塞是**深度链路最后一段**：`Device` 能建纹理了，但 `CreateRTVHeapDescriptorView` / `CreateDSVHeapDescriptorView` 只占槽不建真视图——拿到深度纹理也绑不上，深度/模板清除因此没有可用的目标。3D 场景做不了。

链路之外未通的是**绑定层**：纹理/采样器描述符只占槽、Vulkan 侧没有可用采样器、表绑定写死 `{Standard,0}` 且忽略 offset、根描述符六个入口全 `// TODO`、Buffer SRV 的 descriptor type 与 usage 不匹配。底层生命周期与并发问题（单 fence、描述符池不回收、关闭顺序、JobSystem 队列遗弃）在"能出图"之后仍会继续咬人。

---

## 1. 总览

**32 条编号条目 + 11 条 N 条目。** 状态只有两种：**未修复** / **部分修复**（写清还缺哪一半）。

| 编号 | 级别 | 位置 | 问题 | 后果 |
|---|---|---|---|---|
| P1-1 | 功能缺失 | `CommandListVK_RootSignature.cpp` 六个 `Set*Root{ConstantBuffer,ShaderResource,UnorderedAccess}View` | 函数体全是 `// TODO` | 根描述符调用不发出绑定，表绑定另见 P1-2 |
| P1-2 | 逻辑错误 | `CommandListVK_RootSignature.cpp::SetGraphicsRootDescriptorTable` / `::SetComputeRootDescriptorTable` | 绑 descriptor set 时 heap 写死 `{Standard,0}`，且忽略 `offsetInDescriptorsFromTableStart` | 多表/带偏移时绑到同一份错误 set |
| P1-3 | 功能缺失 | `VulKanRHI` `RHIResourceVulKan.cpp::DeviceVulKan::CreateSamplerState` | 直接 `return nullptr`；`DeleteSamplerState` 空体 | 采样器永不可用，写 descriptor 必带空指针 |
| P1-7 | 逻辑错误 | `RHIPipelineStateD3D12.cpp::Initialize`、`RHIPipelineStateVulkan.cpp::Initialize` | D3D12 的 `PrimitiveTopologyType` 写死 `TRIANGLE`，Vulkan 的 `InputAssemblyState.topology` 写死 `TRIANGLE_LIST` | 点/线/细分拓扑不可用；与 `IASetPrimitiveTopology` 不一致时校验层报错 |
| P1-9 | 内存安全 | `RHIResourceVulKan.cpp::DeviceVulKan::CreateBuffer`、`RHIResourceD3D12.cpp::DeviceD3D12::CreateBuffer` | 256 对齐后改写 `desc.SizeInBytes`，`memcpy` 仍用对齐后尺寸拷 `InitialData` | 调用方按原尺寸分配 → **越界读**（两后端同源） |
| P1-10 | 逻辑错误 | `RHIRootSignatureVulKan.cpp`（保存 `PushRangeIndex`）、`CommandListVK_RootSignature.cpp`（消费） | push-constant range 下标在合并前保存、合并后使用；`PushConstantBaseOffset32` 恒 0 | 多个 `Constants` 参数时偏移/范围错位，常量互相覆盖 |
| P1-11 | 功能缺失 | `DescriptorViewVulKan.cpp::CreateStandardHeapDescriptorView(RHITexture*)`、`::CreateSamplerHeapDescriptorView` | 只 `Allocate()` 一个槽位，不建 `VkImageView`/`VkSampler`、不写 descriptor | 句柄"看起来有效"但无法绑到 GPU |
| P1-12 | 逻辑错误 | `RHIResourceVulKan.cpp::ToVulkanBufferUsageFlags`、`DescriptorHeapVulKan.cpp::WriteSRVToSet` | Buffer SRV 写成 `STORAGE_BUFFER`，但创建时只声明了 `STORAGE_TEXEL_BUFFER` / `UNIFORM_TEXEL_BUFFER` | 违反 usage/descriptor 匹配，校验层报错、采样读不到 |
| P1-13 | 功能缺失 | `DescriptorViewD3D12.cpp::CreateStandardHeapDescriptorView(RHITexture*)`、`::CreateSamplerHeapDescriptorView` | 纹理描述符从 **sampler 堆** 分配，`Type` 被忽略，不创建 SRV/UAV；采样器入口只占槽 | 句柄属于错误的堆类型，必然绑不上 |
| P1-14 | 正确性 | `CommandListDX12_Resource.cpp::CommandListD3D12::CopyResource` | 对 `RHIResource*` 做 `static_cast<BufferD3D12*>`，无类型校验 | 传纹理进去即 UB |
| P1-17 | 逻辑错误 | `RHIResourceD3D12.cpp`（CB 对齐判断） | 判 `flag == BufferBindFlag::ConstantBuffer`，组合标志会漏 | CB + 其他标志组合时不对齐，CBV 无效；VK 侧用 `EnumHasAnyFlags`，是对的 |
| P1-19 | 正确性 | `RHISPIRVGenerationReflection.cpp`（push constant 循环） | 把 push constant 当普通 descriptor 读 `DescriptorSet`/`Binding` decoration | 缺省拿到 0/0，混进 `resourcesBySet[0]` 与真实资源冲突 |
| P2-1 | 性能/语义 | `Internal/RHICommandListVulKan.h`（`m_inFlightFence`）、`RHICommandListVulKan.cpp::ExecuteCommandLists` | 只有 1 个 fence，3 张后缓冲被串行化 | 实际只有 1 帧在飞，CPU/GPU 无法重叠 |
| P2-2 | 资源管理 | `RHICommandListVulKan.cpp::ExecuteCommandLists`、`Internal/RHICommandListVulKan.h`（`m_RenderFinishedSemaphores`） | 信号量在 `ExecuteCommandLists` 里按 `SwapChainBackBufferCount` 动态 `resize` 后重建，数量变化时旧句柄被直接覆盖、没有 `vkDestroySemaphore`；构造函数里那段创建代码整段注释留着，成员上还挂着 `// TODO: 实现创建功能` | 改尺寸漏信号量；注释与 TODO 已经和实现对不上，是过期记录 |
| P2-3 | 语义隐患 | `RHICommandListD3D12.cpp::ExecuteCommandLists` / `::EndFrame` | 提交时写 `m_FrameFenceValues[m_CurrentFrameIndex]`，槽号到 `EndFrame` 才更新 | 记进数组的是上一帧槽位，能跑但语义错 |
| P2-4 | 性能 | `RHIResourceD3D12.cpp::CreateBuffer`、`RHIResourceVulKan.cpp::CreateBuffer` | 带 `InitialData` 时内部直接 `WaitForGPU` | 加载期完全同步，无异步上传 |
| P2-5 | 性能/扩展性 | `RHIResourceVulKan.cpp::CreateBufferAndMemory` | 每个 buffer 一次 `vkAllocateMemory` | 无 sub-allocation，受 `memoryTypeCount`/`maxMemoryAllocationCount` 限制 |
| P2-7 | 健壮性 | `RHICommandListVulKan.cpp::Present`、`RHICommandListD3D12.cpp::Present` | `Resize` 路径两侧都有，但 **Present 返回过期/遮挡时仍不重建**；VK 只打警告，D3D12 只判 `DEVICE_REMOVED/RESET` | Present 持续返回异常时不会自愈 |
| P2-8 | 性能 | `RHICommandListVulKan.cpp::DeviceVulKan::CreateCommandList`、`Internal/RHICommandListVulKan.h`（析构） | 每次 `vkAllocateCommandBuffers(1)`，析构不释放（靠 pool 连带回收） | 每帧新建 command buffer，长期开销白付 |
| P2-9 | 资源泄漏 | `DescriptorHeapVulKan.cpp::Free` | 只清本地记录，全程没有 `vkFreeDescriptorSets` / `vkResetDescriptorPool` | 反复分配/释放持续消耗池，最终耗尽 |
| P2-10 | 生命周期 | `RHIVulKan.cpp::DeviceVulKan::Shutdown` | 先 reset 4 个描述符堆与 3 个队列，之后才 `vkDeviceWaitIdle` | 已提交命令仍引用这些 set 时销毁，违反 Vulkan 生命周期 |
| P2-11 | 生命周期 | `RHID3D12.cpp::DeviceD3D12::Shutdown`、队列析构 | `Shutdown` 先 reset 4 个堆，队列析构里才 `WaitForGPU` | 堆先于 GPU 完成销毁，同步责任错位 |
| P2-12 | 内存泄漏 | `RHIRootSignatureD3D12.cpp::TranslateRanges` | `new[]` 后序列化完不 `delete[]` | 每建一次根签名泄漏 range 数组 |
| P2-13 | 语义错误 | `RHIResourceD3D12.cpp::BufferD3D12::Unmap` | Upload 的 `Unmap` 仍报告零字节写入（Readback 已声明读取范围） | CPU 写入范围无法如实交给驱动 |
| P2-15 | 正确性 | `Core/Private/Jobsystem/JobSystem.cpp::Uninstall` / `::Wait` / `::WorkerLoop` | 置 `running=false` 后 join，工作线程最多再跑 1 个任务，队列剩余无人消费 | 等待这些任务句柄的 `Wait` 永久空转（`yield` 死循环） |
| P2-16 | 死锁 | `JobSystem.cpp::ScheduleBatch` | 持 `queueMutex` 时调用用户工厂 `factory(i)` | 工厂内再 `Schedule` 即重入非递归锁 → 死锁 |
| P2-19 | 越界访问 | `DescriptorHeapD3D12.cpp::GetDescriptorHeapView`、`DescriptorHeapVulKan.cpp::GetDescriptorHeapView` | 两端都只校验句柄类型，不校验 `index < Capacity` | 越界索引访问 `m_Descriptors[index]` |
| P2-20 | 语义不一致 | `SwapChainVulkan.cpp::ChooseSwapPresentMode`、`SwapChainD3D12.cpp::Initialize` + `RHICommandListD3D12.cpp::Present` | VK 选 present mode 完全不看 `m_desc.VSync`（恒优先 `MAILBOX`）；D3D12 建链不带 `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING`，`Present` 也从不传 `DXGI_PRESENT_ALLOW_TEARING` | `VSync = false` 两端不是一回事：VK 的 `Present` 不阻塞、帧计数虚高且大量帧被丢弃，D3D12 仍被合成器压到刷新率（120Hz 屏即 120 帧） |
| P3-1 | 构建隐患 | `VulKanRHI` 多个头（`RHIVulkan.h`、`RHICommandListVulKan.h`、`RHIResourceVulKan.h`、`DescriptorHeapVulKan.h`、`RHIRootSignatureVulKan.h`、`RHIPipelineStateVulkan.h`、`RHIFormatVulkan.h`） | `VK_USE_PLATFORM_WIN32_KHR` / `VK_USE_PLATFORM_WAYLAND_KHR` 用 `#define` 写在 `#include <vulkan/vulkan.h>` **之后** | 靠显式 include 平台头兜住，能编过；`vulkan.h` 自身平台分支未启用，包含顺序仍敏感 |
| P3-2 | 可维护性 | `CommandListVK_*` 全体 | 失败路径混用「静默 `return`」和 `ThrowErrorMessage` | 半成品不报错，只能靠校验层兜底 |
| P3-4 | 测试 | `Tests/TestHelloTriangle/TestHelloTriangle.cpp` | 断言依赖 `graphicsPSO->IsValid()`，未按后端或能力差异给出可读原因 | 后端能力不足时失败点远离真因 |
| P3-5 | 测试 | `Tests/TestSwapChain/TestSwapChain.cpp` | `WM_DESTROY` 里直接 `return 0` 不发退出消息；循环 `while(true)` 只靠 5 秒超时退出 | 关窗后仍向已销毁窗口的交换链提交，直到超时 |

### 未编号条目

| 编号 | 位置 | 问题 | 后果 |
|---|---|---|---|
| N1 | `DescriptorHeapVulKan.cpp::AllocateDescriptorSet` / `::Free` / 析构 | 每个描述符新建一条 1-binding `VkDescriptorSetLayout`，`Free` 只 `Release()` 绑定，堆析构只毁 pool，layout 从不销毁 | 长期反复分配持续泄漏 descriptor set layout |
| N2 | `RHIPipelineStateVulkan.cpp`（计算管线 `Initialize`） | 局部 `VkPipelineLayoutCreateInfo`（`setLayoutCount=0`、`pushConstantRangeCount=0`）从未使用，实际传的是 `rootSig->GetPipelineLayout()` | 死代码，易误读为"计算管线用了独立 layout" |
| N3 | `RHIResourceVulKan.cpp` `BufferVulKan::GetGPUVirtualAddress` / `ShaderResourceViewVulKan::GetGPUVirtualAddress` | 前者恒返回 0；后者对纹理返回 `VkImageView` 句柄、对 buffer 返回 `m_Offset` | Vulkan 没有"buffer GPU 虚拟地址"这一公共概念；非零值看起来"有效"，更容易误导 root descriptor 路径 |
| N5 | `Tests/TestSwapChain/TestSwapChain.cpp`、`Tests/TestHelloTriangle/TestHelloTriangle.cpp` | 用 `ImageIndex` 直接索引 `cmdPools[ImageIndex]` / `cmdLists[ImageIndex]`，未校验 `< RHI_MULTI_BUFFERING` | `AcquireNextImage` 返回 `UINT32_MAX` 时越界 |
| N7 | `RHICommandListD3D12.cpp` / `RHICommandListVulKan.cpp` `::SetGraphicsQueueRequirements` | 第一句就是 `if (Info->GetType() != ...)`，`Info == nullptr` 崩在虚调用上；紧接着的 `SafeCast` 判空说明本意要判 | 接口收裸指针，调用方传空即崩 |
| N8 | `SwapChainVulkan.cpp` / `SwapChainD3D12.cpp` `::GetGraphicsQueueRequirements` | 每次调用 `std::make_unique`，而两个测试在帧循环里每帧调一次，随后 `SetGraphicsQueueRequirements` 又整份拷贝 | 一帧一次 new/delete 的纯冗余；结构只有 5 个字段，生命周期就是本帧 |
| N9 | `RHIInterface.h` `Device::CreateBuffer` | 形参是 `BufferDesc&` 而非 `const BufferDesc&`，后端借机就地改写调用方对象 | 调用方 desc 被静默改大，`const` 语义丢失，无法传临时对象 |
| N12 | `RHIVulKan.cpp`（Wayland 分支 `vkCreateWaylandSurfaceKHR`） | 把 `NativeWindowHandle::hwnd` 当 `wl_surface*`、`hinstance` 当 `wl_display*` | 字段名仍是 Windows 语义，跨平台调用方极易传错 |
| N13 | `SwapChainVulkan.cpp`（`SwapChainFormat_RHI` 全局） | RHI 格式是匿名命名空间里的可变全局，与 `ChooseSwapSurfaceFormat` 实际选中的 `VkFormat` 无绑定 | 走到"取第一个可用格式"兜底时，image 与 PSO 再次静默错位，sRGB 编解码也会丢 |
| N14 | `RHIVulKan.cpp`（`appInfo.apiVersion`） | 声明 1.2，而 DXC 默认产 SPIR-V 1.6，校验层每次 `vkCreateShaderModule` 报版本不匹配 | 驱动宽容则能出图，严格实现可能创建失败 |
| N16 | `DescriptorViewD3D12.cpp::CreateDSVHeapDescriptorView`、`DescriptorViewVulKan.cpp::CreateDSVHeapDescriptorView`（RTV 同理） | 两端都只 `return m_pDSVHeap->Allocate()`，不建 `D3D12_CPU_DESCRIPTOR_HANDLE` 指向的描述符、不建 `VkImageView` | 深度纹理造出来了也绑不上：D3D12 重新触发校验层 ID 680，Vulkan 直接丢弃深度附件。视图 aspect 必须复用 `Internal/VulkanStateConversion.h::GetImageAspectMask`，否则 D16/D32 会在视图上再错一次 |

---

## 2. 详细条目

### P1-1 Vulkan 无 root-level CBV/SRV/UAV

D3D12 允许根签名里直接放一个 GPU 虚拟地址的 CBV/SRV/UAV，Vulkan 没有这个概念；六个函数体全是 `// TODO`，debug 模式只靠 `CHECK_BUFFER_TYPE` 打 warning。叠加 N3（buffer 地址恒 0），VK 侧连地址都取不到。

三条出路，按改动量排：

1. **每 root 参数一个极小 descriptor set**：为每个 `RootDescriptor` 参数建 1-binding set layout，绑定时 `vkUpdateDescriptorSets` 写一条再 `vkCmdBindDescriptorSets`；
2. **`VK_KHR_push_descriptors`**：`vkCmdPushDescriptorSetKHR`，零分配，需在 device 创建时启用并给 pipeline layout 加 `PUSH_DESCRIPTOR` 位；
3. **统一降到 table + offset**：Vulkan 侧不需要新原语，但会改变上层用法。

建议短期先立约束「Vulkan 后端只保证 descriptor table + 32bit constants」并写进公共头。

### P1-2 descriptor set 绑定写死 heap 和 index

`layoutInfo`、`tableParam` 取出来完全没用，`offsetInDescriptorsFromTableStart` 被丢弃。只要一个 PSO 里有两个 descriptor table，或表起点不是 0，两次绑定都会落到同一份 set → 采样到错误资源，且不报错。

修法：用 `RootParameterDesc` 里的堆类型而非常量 `Standard`；用 `offsetInDescriptorsFromTableStart` 定位到具体 `DescriptorSetBinding`；`layoutInfo` 用于校验 binding 数量与 layout 是否匹配。

### P1-3 采样器完全不可用

`DeviceVulKan::CreateSamplerState` 直接 `return nullptr`，`DeleteSamplerState` 空体。D3D12 侧正常（`RHIResourceD3D12.cpp` 的 `CreateSamplerState` 走 `CreateSampler` 并占 sampler 堆槽），所以这是**两后端行为不一致**，不只是缺功能。

修法：`vkCreateSampler`，从 `SamplerStateDesc` 转 `filter`（min/mag/mipmap）、`addressMode`（U/V/W）、`maxAnisotropy`、`compareOp`、`borderColor`；`DeleteSamplerState` 里 `vkDestroySampler` 并置空。

### P1-7 拓扑类型写死

D3D12 的 `psoDesc.PrimitiveTopologyType` 恒为 `D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE`；Vulkan 的 `InputAssemblyState.topology` 恒为 `VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST`。点列表、线列表、线带、细分补丁全部被当成三角形处理；PSO 与 `IASetPrimitiveTopology` 不一致时 D3D12 校验层报错，不报错时结果也是错的。

修法：从 `desc.PrimitiveTopology` 推导（POINT→`POINT`、LINE/LINE_STRIP→`LINE`、TRIANGLE/TRIANGLE_STRIP→`TRIANGLE`、PATCH→`PATCH`）。`PATCH` 还要配合 HS 存在才生效。Vulkan 侧 `CommandListVK_InputAssembly.cpp` 的 `ToVkPrimitiveTopology` 已写好映射，缺的只是 PSO 里接上它。

### P1-9 常量缓冲区初始化越界读（两后端同源）

`CreateBuffer` 先按常量缓冲区规则把 `desc.SizeInBytes` 对齐到 256——这一步改的是**引用传入的调用方 desc**；随后又用这个已放大的尺寸 `memcpy` `InitialData`。调用方只按原尺寸分配，于是最多多读 255 字节，属堆越界读（UB，调试运行时不保证复现）。

修法：进函数先存 `const uint64_t providedBytes = desc.SizeInBytes;`，对齐只用于**资源创建尺寸**；`memcpy` 用 `providedBytes`，对齐出来的尾部 `memset` 0。两端都要改。

### P1-10 push-constant 合并后仍用旧索引

每个 `RootParameterType::Constants` 参数在**合并前**把自己的下标存进 slot（`slot.PushRangeIndex = temp_pushConstantRanges.size()`），随后 `MergePushConstantRanges` 把同 stageFlags 的 range 合并、重排 offset，绑定时却拿旧下标 `GetPushConstantRange(slot.PushRangeIndex)` 去查新数组；`PushConstantBaseOffset32` 又恒为 0。

影响：只要有两个及以上 `Constants` 参数（或合并让数组变短），就会取到错误的 range —— `offset`/`size`/`stageFlags` 全错，`vkCmdPushConstants` 写到错误偏移甚至越界，常量互相覆盖。

修法：`MergePushConstantRanges` 返回时同步产出「旧下标 →（新下标, 新内偏移）」映射，回写每个 slot；不要长期保存临时下标。

### P1-11 纹理/采样器描述符只有槽位、没有真正的 view

`CreateStandardHeapDescriptorView(RHITexture*, DescriptorRangeType)` 与 `CreateSamplerHeapDescriptorView(const SamplerStateDesc&)` 都只 `Allocate()`，`Texture` / `Type` / `desc` 完全没用。对比同文件 buffer 版本的 CBV/SRV/UAV：确实 `new` 视图对象并 `Set*Descriptor`。

影响：纹理 SRV/UAV 的句柄是"有效外观的空槽"——`GetDescriptorHeapView` 能取到槽，但里面 `ViewType == RRT_None`，写进 set 就是空 `imageView`。与 P1-3 叠加，Vulkan 侧完全没有可用的纹理采样路径。

修法：建 `VkImageViewCreateInfo`（`viewType` 按 1D/2D/3D/Cube、`format` 取 `VkFormat`、`subresourceRange` 按 mip/layer，aspect 复用 `GetImageAspectMask`）→ `vkCreateImageView` → 包成 `ShaderResourceViewVulKan` → `SetSRVDescriptor(handle, view)`；采样器同理 `vkCreateSampler`。失败时 `Free(handle)` 并返回空句柄。

### P1-12 Buffer SRV 的 descriptor type 与 usage 不匹配

创建时 `ShaderResource` 只加 `STORAGE_TEXEL_BUFFER_BIT | UNIFORM_TEXEL_BUFFER_BIT`，写入时 `WriteSRVToSet` 走 buffer 分支却用 `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`。`STORAGE_BUFFER` 要求 buffer 带 `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`：校验层报 `VUID-VkWriteDescriptorSet-descriptorType-00330` 一类错误，不开校验层则是"绑上了但读不到/读垃圾"。UAV 路径带 `STORAGE_BUFFER_BIT`，与写入类型匹配，问题只在 SRV。

修法二选一：(a) SRV 写成 `UNIFORM_TEXEL_BUFFER` 并配 `VkBufferView`；(b) 给 `ShaderResource` 补 `STORAGE_BUFFER_BIT` 保持 `STORAGE_BUFFER` 语义。选哪个取决于约定的是 structured buffer 还是 typed buffer——建议在 `BufferBindFlag` 注释里写死。

### P1-13 D3D12 纹理描述符进错堆

`CreateStandardHeapDescriptorView(RHITexture*, Type)` 从 `m_pSamplerHeap` 分配，`Type` 未使用；`CreateSamplerHeapDescriptorView` 也只占槽不建 sampler。句柄因此属于错误的堆类型，`SetGraphicsRootDescriptorTable` 绑上去必然无效。

修法：按 `Type` 选堆并 `CreateShaderResourceView` / `CreateUnorderedAccessView`；采样器走 `CreateSampler`。注意 D3D12 真正的采样器创建在 `RHIResourceD3D12.cpp::CreateSamplerState`，是可用的——本条针对的是 `DescriptorViewD3D12` 里按 `SamplerStateDesc` 走的那条占位入口。

### P1-14 D3D12 `CopyResource` 无类型校验

两个参数都被 `static_cast` 成 `BufferD3D12*` 再取 `GetResource()`，没有类型判断。传纹理进去就是按错误的类型解释内存，UB。

修法：先判 `RHIResourceType` 分派到 Buffer / Texture 分支（纹理分支顺带就是上传通路要补的一半），或在入口拒绝不支持的类型。

### P1-17 D3D12 CB 对齐判断用相等

对齐判断写 `flag == BufferBindFlag::ConstantBuffer`，组合标志（如 `ConstantBuffer | ShaderResource`）会漏，CBV 因此无效。Vulkan 侧用的是 `EnumHasAnyFlags`，是对的。

修法：改成 `EnumHasAnyFlags(flag, BufferBindFlag::ConstantBuffer)`。

### P1-19 SPIR-V 反射把 push constant 当普通 descriptor

push constant 循环读 `DecorationDescriptorSet` / `DecorationBinding` 并 `resourcesBySet[res.set].push_back(res)`。push constant 按 SPIR-V 规范**没有** set/binding decoration，`get_decoration` 落到默认 0 → 被塞进 set 0，和真实资源撞号。

影响：上层按 set/binding 找资源会命中错条目（把 CB 认成 push constant），D3D12 侧生成的根签名参数也会多出一组假资源。

修法：push constant 走独立类别（`reflection.pushConstants`），只取 `type_id` 的 `declared_struct_size` 和成员偏移，不进 `resourcesBySet`。

### P2-1 / P2-2 Vulkan 帧同步只有 1 个 fence

`BeginFrame` 只等 `m_inFlightFence`，`ExecuteCommandLists` 用同一个 fence 做完成信号。交换链有 3 张图，CPU 侧只有 1 个 fence，第 2、3 帧无法与第 1 帧重叠——三缓冲退化成单缓冲。

信号量的创建现在放在 `ExecuteCommandLists` 里按需做：`m_RenderFinishedSemaphores.size() != SwapChainBackBufferCount` 时先 `resize` 再逐个 `vkCreateSemaphore`。`resize` 变小时不销毁旧句柄，句柄被直接覆盖，来回改尺寸会漏。同一个功能在构造函数里还留着一整段被注释掉的创建代码，成员声明处挂着 `// TODO: 实现创建功能`——三处（实现、注释代码、TODO）互相对不上，属于过期记录，应该直接删掉两处。

修法：`std::vector<VkFence> m_inFlightFences`（大小 = 后备缓冲数），`BeginFrame` 等 `[m_CurrentFrameIndex]`，提交 signal 同一个，`EndFrame` 里 `(m_CurrentFrameIndex+1) % N`（与 D3D12 的 `m_FrameFenceValues[]` 同思路）。信号量 resize 前先 `vkDestroySemaphore` 旧条目。

### P2-3 D3D12 fence 记账时序错位

`ExecuteCommandLists` 里写 `m_FrameFenceValues[m_CurrentFrameIndex] = m_CurrentFenceValue`，但槽号要到 `EndFrame` 才换成 `imageIndex`。能跑（每帧覆盖写），但 `m_FrameFenceValues[i]` 的语义变成"i 槽上一次提交的值"，与 `BeginFrame` 读的槽错开一帧；以后把 `BeginFrame` 改成更严格的等待策略就会变成偶发 hang。

修法：`AcquireNextImage` 之后立刻 `m_CurrentFrameIndex = imageIndex`，`ExecuteCommandLists` 里再写本帧 fence 值。

### P2-4 资源创建内部同步等待 GPU

两端 `CreateBuffer` 带 `InitialData` 时都是「建 staging → 录拷贝 → 提交 → `WaitForGPU()`」，等待阻塞主线程。加载期每建一个大 buffer 就全球串行一次。

修法：拆两段——`CreateBuffer` 只建资源并返回上传请求句柄，拷贝在帧内统一的 upload pass 里批量录进同一个 copy command list，帧末一次等 fence（staging ring + deferred upload）。

### P2-5 Vulkan 无 sub-allocation

每个 buffer 一次 `vkAllocateMemory`。设备级 `maxMemoryAllocationCount` 常见只有 4096 左右，大量小 buffer 会直接分配失败；每份分配还都按 `memoryType` 对齐，显存浪费明显。D3D12 的 committed resource 有驱动分配器兜底，Vulkan 没有。

修法：按 `memoryTypeIndex` 分桶的线性分配器（每桶一个大 `VkDeviceMemory` + free list），`CreateBuffer` 从桶里切偏移并 `vkBindBufferMemory(..., offset)`，销毁时归还。

### P2-7 交换链 Present 侧不自愈

`Resize` 路径两侧都有：VK 在 `AcquireNextImage` 遇 `OUT_OF_DATE` 时 `vkDeviceWaitIdle` → 重建链与视图，D3D12 由测试的 `WM_SIZE` 触发。

仍缺的是 **Present 侧**：VK `Present` 对 `VK_ERROR_OUT_OF_DATE_KHR` / `VK_SUBOPTIMAL_KHR` 只 `WarningCapture`；D3D12 `Present` 只识别 `DEVICE_REMOVED/RESET`，对 `DXGI_ERROR_OUT_OF_DATE` / `DXGI_STATUS_OCCLUDED` 无处理。

修法：Present 返回过期/遮挡时走与 `Resize` 相同的重建路径——等 GPU 空闲 → 销毁 RTV 包装（不销毁 swapchain 拥有的 image）→ 建新链 → 重新取 image + 建 view。

### P2-8 命令缓冲不复用

`DeviceVulKan::CreateCommandList` 每次 `vkAllocateCommandBuffers(count=1)`。`CommandPoolVulKan` 析构会 `vkDestroyCommandPool` 连带回收，不会真泄漏，但每帧新建的分配开销和 `RESET_COMMAND_BUFFER_BIT` 的代价都白付。

修法：按 pool 预分配固定数量的 primary buffer 循环使用。

### P2-9 descriptor set 只回收槽位

`Free` 只 `Release()` 本地记录并把槽位归还 `m_FreeList`，全后端没有 `vkFreeDescriptorSets` / `vkResetDescriptorPool` 调用点。

修法：定期 `vkResetDescriptorPool`（等 GPU 空闲）或改用 `FREE_DESCRIPTOR_SET` 池 + `vkFreeDescriptorSets`。

### P2-10 / P2-11 关闭顺序

- VK：`Shutdown` 先 reset 4 个堆、再 reset 3 个队列，最后才 `vkDeviceWaitIdle`——已提交命令仍可能引用这些 set 时被销毁；
- D3D12：`Shutdown` 先 reset 4 个堆，`WaitForGPU` 在队列析构里——堆先于 GPU 完成销毁。

修法：`Shutdown` 开头显式 `WaitForGPU()`（VK 用 `vkDeviceWaitIdle`），再销毁堆与队列。

### P2-12 根签名 range 数组泄漏

`TranslateRanges` 里 `new D3D12_DESCRIPTOR_RANGE[count]`，全文件无 `delete[]`。D3D12 的序列化是立即拷贝、不持有指针，可以安全释放。

修法：`std::vector<D3D12_DESCRIPTOR_RANGE>` 或 `unique_ptr<T[]>`。

### P2-13 D3D12 Upload 写入范围仍缺

Readback 的 `Map` 已声明整个逻辑 Buffer 为读取范围，`Unmap` 的空写入范围符合纯读取用法；Upload 的 `Unmap` 仍报告零字节写入。后续应传实际写入范围，或明确使用整段写入语义。

### P2-15 JobSystem 遗弃任务

`Uninstall` 置 `running=false` 后 join；`WorkerLoop` 的 `while(running)` 使工作线程最多再跑 1 个任务就退出，队列剩余无人消费（`ExecuteTask` 已补异常捕获，任务异常不再拖垮线程，但遗弃逻辑未变）。而 `Wait` 是 `while(counter>0) { TryRunOne(); else yield(); }` → **无限 yield 空转**。

修法：`Uninstall` 里先 `running=false` 阻止新任务入队，再循环 `TryRunOne()` 排空队列，最后 join。

### P2-16 ScheduleBatch 持锁调工厂

`ScheduleBatch` 在 `lock_guard` 作用域内执行 `factory(i)`。工厂里再 `Schedule` 就是重入非递归锁 → 死锁。

修法：先在锁外把 `count` 个 `JobFn` 生成到局部 vector，再进锁批量 `push` 并一次性 `notify_all`。

### P2-19 描述符视图无边界检查

两端 `GetDescriptorHeapView` 都只校验 `handle.IsValid()` 与堆类型，`index` 直接用于 `m_Descriptors[index]`。（同文件的 `Free`、`GetCPUHandle`、`GetAnyDescriptor` 反而有检查，容易误以为整个类都做了。）

修法：两端都补 `if (index >= Capacity) { ThrowErrorMessage(...); return nullptr; }`。

### P3-1 平台宏定义在 include 之后

`VK_USE_PLATFORM_WIN32_KHR` 在 `#include <vulkan/vulkan.h>` 之后才 `#define`，Wayland 分支同样。现状靠显式 include `vulkan_win32.h` / `vulkan_wayland.h` 兜住 `vkCreateWin32SurfaceKHR` / `vkCreateWaylandSurfaceKHR` 的声明，所以能编过；但 `vulkan.h` 自身的平台分支没被启用，换个 TU 顺序仍可能出问题。

修法：移到 `VulKanRHI/CMakeLists.txt`：

```cmake
target_compile_definitions(VulKanRHI PRIVATE VK_USE_PLATFORM_WIN32_KHR VULKANRHI_EXPORTS)
```

### P3-2 静默早退与抛异常混用

`CommandListVK_*` 里大量 `if (...) return;` 的静默早退，同时又混用 `ThrowErrorMessage`。静默早退在 release 下永远不报，是这批 P0/P1 能藏这么久的原因。建议统一：debug 下全部 `ThrowErrorMessage`，release 下至少 `Core::ErrorCapture`。

### P3-4 测试断言不说明原因

`TestHelloTriangle` 里 `CreateGraphicsPipelineState` 之后紧接 `ASSERT_TRUE(graphicsPSO && graphicsPSO->IsValid())`，断言与后端能力耦合，失败时不给可读原因。建议对 `IsValid()` 为 false 的情况单独打一条"后端起不来 + 具体后端"的信息。

### P3-5 交换链测试关窗后继续提交

`WM_DESTROY` 里 `return 0` 不发 `WM_QUIT`，循环 `while(true)` 唯一退出条件是 5 秒超时。用户提前关窗后，循环仍 `AcquireNextImage` 并向已销毁窗口的交换链提交。

修法：`WM_DESTROY` 里 `PostQuitMessage(0)`，循环里判 `WM_MSG == WM_QUIT` 立即 break。

### P2-20 `VSync` 标志两端语义不一致

窗口模式下 D3D12 的 `Present(0, 0)` 不等于"立即上屏"：flip model 且未开 `ALLOW_TEARING` 时帧仍由 DWM 在垂直同步点取走，三个后缓冲占满后 `Present` 阻塞，稳定帧率就是刷新率。Vulkan 侧 `ChooseSwapPresentMode` 恒优先 `MAILBOX`，`Present` 立刻返回（旧帧被替换掉），于是同一个 `VSync = false` 在两端表现为"被节流"和"不节流"，帧率数字不可比。

要立的口径是**标志的含义**，不是某个数字：`VSync = true` → 等垂直同步，两端都锁刷新率且无撕裂；`VSync = false` → 不节流，允许撕裂或丢帧。D3D12 的 `ALLOW_TEARING` 是建链时固定的，所以做法是一律带标志建链（`IDXGIFactory5` 支持时），把 `VSync` 降级成 `Present` 时的 `syncInterval`/`presentFlags` 策略，`ResizeBuffers` 沿用同一组 flags；Vulkan 侧按 `m_desc.VSync` 选 `FIFO`，关闭时才允许 `IMMEDIATE`（真撕裂）→ `MAILBOX`（不撕裂但会丢帧）。

两端都兑现不了"不节流"时（驱动不支持 `ALLOW_TEARING` / `IMMEDIATE`），必须打警告，不能静默退化成 FIFO。

---

## 3. 建议修复顺序

0. **打通深度链路（N16 → P1-7）**。N16 是第一块骨牌：视图不真建，深度纹理就绑不进 scope，`ClearDepthStencilView` 也没有可用目标。P1-7 顺带做，因为改 PSO 描述时本来就要动同一段代码。
1. **描述符链路（P1-2 → P1-11 → P1-12 → P1-1）**：先修"绑错 set""空纹理槽位""descriptor type 不匹配"三个硬错误，再决定 root descriptor 的长期方案（推荐先立「Vulkan 只支持 descriptor table + push constant」的约束）。P1-3 与 P1-11 一起做，否则采样器仍是空指针。
2. **内存安全（不依赖图形链路，可以现在修）**：P1-9（CB 对齐后越界读，两端）、P2-19（两端视图越界）、N9（`CreateBuffer` 形参收回 `const`）。P3-1 也可独立修。
3. **P1-10 / P1-19**：push-constant 索引与反射分类，都是"绑定看起来成功但值不对"的隐蔽错误，做多参数/多资源场景前必须修。
4. **P1-13 / P1-14 / P1-17**：D3D12 纹理描述符进对堆、`CopyResource` 类型分派、CB 对齐判断——可以合成一次"小命令与小判断补齐"。
5. **P2-1 / P2-2 / P2-3 / P2-15 / P2-16**：同步正确性与并发。JobSystem 两条影响 `SubsystemControl` 退出，建议和第 2 步一起处理。
6. **P2-9 / P2-10 / P2-11 / P2-12 / P2-13**：生命周期与上传写入范围，结合校验层验证。
7. **P2-4 / P2-5 / P2-7 / P2-8 / P3-5**：性能、交换链 Present 侧自愈与测试收尾。P2-20 与 P2-7 同在 Present 路径，可以一起做。

---

## 4. 待验收

只留尚未满足的判据。

- [ ] Vulkan 整帧循环通过验证层检查（`vkCmdDraw` 相关已清零；`vkCreateShaderModule` 仍有 SPIR-V 版本不匹配，见 N14）
- [ ] ASan 下创建 256 对齐的 CB，无越界读告警（P1-9）
- [ ] 一个 PSO 带 2 个 Constants 参数（同 stageFlags 触发合并），两个常量都读到正确值（P1-10）
- [ ] 纹理 + 采样器用例：两后端采样结果一致，VK 侧无 descriptor 相关 error（P1-3 / P1-11 / P1-12 / P1-13）
- [ ] 改窗口尺寸连续 20 次不崩、不出 `OUT_OF_DATE` 死循环（P2-7 的 Present 侧）
- [ ] 「关背面剔除 + 开 alpha blend + 开深度测试」用例两后端出图一致（缺真实 DSV：N16）
- [ ] 创建一个深度缓冲并清成 1.0，两端读回一致（N16）
- [ ] 一张 PSO 带两个 descriptor table（第二个带非零偏移）用例两后端一致（P1-2）
- [ ] 创建 100 个 buffer 的耗时：只发生 1 次 GPU 往返（P2-4）
- [ ] `JobSystem::Uninstall` 后队列已排空，无 `Wait` 空转（P2-15）；`ScheduleBatch` 内工厂再 `Schedule` 不死锁（P2-16）
- [ ] `TestSwapChain` 手动关窗后 1 秒内退出，不跑满 5 秒（P3-5）
- [ ] PSO 的 `RenderTargetFormats` / `DepthStencilFormat` 与当前 Rendering 附件不匹配时给出错误（格式尚未进入 `RHIRenderingDesc`，暂时无从比对）
- [ ] `VSync = true` 时两端都锁在刷新率且不撕裂；`VSync = false` 时两端 `Present` 都不阻塞（或明确打警告说兑现不了），同一台机器上两端的提交速率同量级（P2-20）

---

## 5. 审查范围与假设

**已逐行读过**：`RHI` 公共层（`RHIInterface.h`、`IRHIModule.h`、`RHICommandList.h`、`RHIResource.h`、`RHIRootSignature.h`、`RHIPipelineState.h`、`Common/RHIDefinitions.h`、`Common/RHITypes.h`、`RHILoader.cpp`、`RHIPlatformDetection.cpp`、`RHIShaderCompiler/*`）；`D3D12RHI` 与 `VulKanRHI` 的全部 `Private`/`Internal` 实现（含两端 9 个 `CommandList*_*`）；`Core` 的 `JobSystem.cpp`、`BinaryRW.h`、`Checker.h`；`Tests` 的五个测试目标。

**未展开**：`Core` 其余部分（日志捕获、断言宏、`SubsystemControl`）、`SPIRV-Cross` 与 `DirectXShaderCompiler` 第三方、`SingleHeaderInit*`、`ThirdParty` 全部。

**假设**：

- Vulkan SDK 需自行安装（仓库不再包含 `ThirdParty/VulkanSdk`）；Debug 运行还要求可用的 `VK_LAYER_KHRONOS_validation`。
- 清单以源码回读为准；涉及"能出图"的判断以实际运行 `TestHelloTriangle`（双后端）、`TestSwapChain`、`TestBufferCopy`、`TestShaderCompile`、`TestTextureCreate` 为依据。