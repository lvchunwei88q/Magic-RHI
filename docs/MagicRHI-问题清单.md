# Magic-RHI 问题清单（D3D12 / Vulkan 双后端）

> 基线：HEAD `4fc34e9`，`VERSION` 0.28.5.2（2026-12-21 复核）。
> 口径：**只列未解决的问题**。修好的直接删掉，不写"已修复"、不保留闭环记录；编号空缺即已移除，不重排。
> 定位到**文件 + 函数**，不写行号——行号每次改动都会漂，函数名不会。

---

## 0. 一句话结论

接口按 D3D12 语义建模：**D3D12 后端是透传方，Vulkan 后端是翻译方**。固定功能状态已是值语义（`RHIDefinitions.h` 描述结构 + 两端逐字段转换 + `ValidateDepthStencilState` 抛异常）；CBV / SRV / UAV / Sampler 描述符创建已在双后端落地（`RHIDescriptorHeap::CreateConstantBufferView / CreateShaderResourceView / CreateUnorderedAccessView / CreateSampler`，2026-12-21 双后端测试通过）。

当前最硬的阻塞从"视图描述符是空壳"变成了**描述符绑定层**：D3D12 `SetDescriptorHeaps` 与两端 `Set*RootDescriptorTable` 都是空实现，Vulkan 六个根描述符入口仍是 `TODO`，且 Vulkan 描述符堆自建的 set layout 与根签名按表建的 layout 尚未统一。第二阻塞是**离屏 RTV/DSV 没有创建入口**：旧 `DescriptorView*` 占位实现随重构删除后，公共 `Device` 还没有从 `RHITexture` 建 RTV/DSV 的接口，深度/离屏渲染暂时无可用目标。此外纹理上传通路、PSO 拓扑/MSAA/tessellation 收尾和一批早期正确性问题仍在。

---

## 1. 总览

**23 条编号条目 + 9 条 N 条目。** 状态只有两种：**未修复** / **部分修复**（写清还缺哪一半）。

| 编号 | 级别 | 位置 | 问题 | 后果 |
|---|---|---|---|---|
| P1-1 | 功能缺失 | `CommandListVK_RootSignature.cpp` 六个 `Set*Root{ConstantBuffer,ShaderResource,UnorderedAccess}View` | 函数体全是 `// TODO` | 根描述符调用不发出绑定；`BufferVulKan::GetGPUVirtualAddress` 恒 0 |
| P1-2 | 功能缺失 | `CommandListDX12_RootSignature.cpp::SetDescriptorHeaps / SetGraphicsRootDescriptorTable / SetComputeRootDescriptorTable`；`CommandListVK_RootSignature.cpp::SetGraphicsRootDescriptorTable / SetComputeRootDescriptorTable` | 两端函数体均为空实现（注释为 "reworked with the new heap/allocator interface"） | 任何描述符表绑定都是 no-op，CBV/SRV/UAV 描述符建了也绑不到 shader |
| P1-7 | 逻辑错误 | `RHIPipelineStateD3D12.cpp::Initialize(Graphics)`、`RHIPipelineStateVulkan.cpp::Initialize(Graphics)` | 拓扑类型写死三角形、SampleCount 写死 1；Vulkan PATCH 无 tessellation state | 点/线/细分拓扑与 MSAA 不可用；与 `IASetPrimitiveTopology` 不一致时校验层报错 |
| P1-9 | 内存安全 | `RHIResourceD3D12.cpp::DeviceD3D12::CreateBuffer`、`RHIResourceVulKan.cpp::DeviceVulKan::CreateBuffer` | 256 对齐后改写 `desc.SizeInBytes`，`memcpy` 仍用对齐后尺寸拷 `InitialData` | 调用方按原尺寸分配 → **越界读**（两后端同源） |
| P1-10 | 逻辑错误 | `RHIRootSignatureVulKan.cpp::Initialize`（保存 `PushRangeIndex`）、`CommandListVK_RootSignature.cpp`（消费） | push-constant range 下标在合并前保存、合并后使用；`PushConstantBaseOffset32` 恒 0 | 多个 `Constants` 参数时偏移/范围错位，常量互相覆盖 |
| P1-12 | 逻辑错误 | `RHIResourceVulKan.cpp::ToVulkanBufferUsageFlags`、`RHIDescriptorHeapVulKan.cpp::WriteBufferDescriptor` | `ShaderResource` 只加 `STORAGE_TEXEL_BUFFER_BIT / UNIFORM_TEXEL_BUFFER_BIT`，没加 `STORAGE_BUFFER_BIT`；buffer SRV 却写成 `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER` | 仅带 `ShaderResource` 的 buffer 在真正绑定/采样时违反 usage/descriptor 匹配；现有测试用例 buffer 同时带 `UnorderedAccess`，因此暂时测不出 |
| P1-14 | 正确性 | `CommandListDX12_Resource.cpp::CommandListD3D12::CopyResource` | 对 `RHIResource*` 直接 `static_cast<BufferD3D12*>`，无类型校验 | 传纹理进去即 UB |
| P1-17 | 逻辑错误 | `RHIResourceD3D12.cpp::DeviceD3D12::CreateBuffer`（`isConstantBuffer` lambda） | 判 `flag == BufferBindFlag::ConstantBuffer`，组合标志会漏 | CB + 其他标志组合时不对齐，CBV 无效；VK 侧用 `EnumHasAnyFlags`，是对的 |
| P1-19 | 正确性 | `RHIShaderCompiler/RHISPIRVGenerationReflection.cpp`（push constant 循环） | 把 push constant 当普通 descriptor 读 `DescriptorSet` / `Binding` decoration | 缺省拿到 0/0，混进 `resourcesBySet[0]` 与真实资源冲突 |
| P1-20 | 逻辑错误 | `RHIDescriptorHeapVulKan.cpp` 构造函数、`RHIRootSignatureVulKan.cpp::Initialize` | 描述符堆自建一个按配额类型排 binding 的 `VkDescriptorSetLayout` + 全局 set；根签名又按每个 `DescriptorTable` 建自己的 layout 并交给 pipeline layout | 两套 layout 互不匹配，后续表绑定接线时无法直接 `vkCmdBindDescriptorSets`，必须先统一方案 |
| P2-3 | 语义隐患 | `RHICommandListD3D12.cpp::ExecuteCommandLists / EndFrame` | 提交时写 `m_FrameFenceValues[m_CurrentFrameIndex]`，槽号到 `EndFrame` 才更新 | 记进数组的是上一帧槽位，能跑但语义错 |
| P2-4 | 性能 | `RHIResourceD3D12.cpp::DeviceD3D12::CreateBuffer`、`RHIResourceVulKan.cpp::DeviceVulKan::CreateBuffer` | 带 `InitialData` 时内部直接 `WaitForGPU`（`:209` / `CopyQueue->WaitForGPU()`） | 加载期完全同步，无异步上传 |
| P2-7 | 健壮性 | `RHICommandListVulKan.cpp::GraphicsCommandQueueVulKan::Present`、`RHICommandListD3D12.cpp::GraphicsCommandQueueD3D12::Present` | Present 返回过期/遮挡时仍不重建；VK 只打警告，D3D12 只判 `DEVICE_REMOVED/RESET` | Present 持续返回异常时不会自愈 |
| P2-8 | 性能 | `RHICommandListVulKan.cpp::DeviceVulKan::CreateCommandList`、`Internal/RHICommandListVulKan.h`（析构） | 每次调用都 `vkAllocateCommandBuffers(1)`，析构不释放（靠 pool 连带回收） | 调用方按帧新建命令列表时分配开销照付 |
| P2-10 | 生命周期 | `RHIVulKan.cpp::DeviceVulKan::Shutdown` | 先 reset 描述符堆与队列，之后才 `vkDeviceWaitIdle` | 已提交命令仍引用这些 set / 资源时销毁，违反 Vulkan 生命周期 |
| P2-11 | 生命周期 | `RHID3D12.cpp::DeviceD3D12::Shutdown`、`RHICommandListD3D12.cpp::GraphicsCommandQueueD3D12::~GraphicsCommandQueueD3D12` | `Shutdown` 先 reset 描述符堆和队列，队列析构里的 `WaitForGPU` 才发生 | 堆先于 GPU 完成销毁，同步责任错位 |
| P2-12 | 内存泄漏 | `RHIRootSignatureD3D12.cpp::TranslateRanges` | `new[]` 后序列化完不 `delete[]` | 每建一次根签名泄漏 range 数组 |
| P2-13 | 语义错误 | `RHIResourceD3D12.cpp::BufferD3D12::Unmap` | Upload 与 Readback 的 `Unmap` 仍传 `D3D12_RANGE(0, 0)`（零字节写入） | CPU 写入范围无法如实交给驱动 |
| P2-15 | 正确性 | `Core/Private/Jobsystem/JobSystem.cpp::Uninstall / Wait / WorkerLoop` | 置 `running=false` 后 join，工作线程最多再跑 1 个任务，队列剩余无人消费 | 等待这些任务句柄的 `Wait` 永久空转（`yield` 死循环） |
| P2-16 | 死锁 | `Core/Private/Jobsystem/JobSystem.cpp::ScheduleBatch` | 持 `queueMutex` 时调用用户工厂 `factory(i)` | 工厂内再 `Schedule` 即重入非递归锁 → 死锁 |
| P3-1 | 构建隐患 | `VulKanRHI` 多个头（`RHIVulKan.h`、`RHICommandListVulKan.h`、`RHIResourceVulKan.h`、`RHIFormatVulkan.h` 等） | `VK_USE_PLATFORM_WIN32_KHR` / `VK_USE_PLATFORM_WAYLAND_KHR` 用 `#define` 写在 `#include <vulkan/vulkan.h>` **之后** | 靠显式 include 平台头兜住，能编过；`vulkan.h` 自身平台分支未启用，包含顺序仍敏感 |
| P3-2 | 可维护性 | `CommandListVK_*` 全体 | 失败路径混用「静默 `return`」和 `ThrowErrorMessage` | 半成品不报错，只能靠校验层兜底 |
| P3-4 | 测试 | `Tests/TestHelloTriangle/TestHelloTriangle.cpp` | 断言依赖 `graphicsPSO->IsValid()`，未按后端或能力差异给出可读原因 | 后端能力不足时失败点远离真因 |

### 未编号条目

| 编号 | 位置 | 问题 | 后果 |
|---|---|---|---|
| N2 | `RHIPipelineStateVulkan.cpp::Initialize(Compute)` | 局部 `VkPipelineLayoutCreateInfo`（`setLayoutCount=0`、`pushConstantRangeCount=0`）从未使用，实际传的是 `rootSig->GetPipelineLayout()` | 死代码，易误读为"计算管线用了独立 layout" |
| N3 | `RHIResourceVulKan.cpp::BufferVulKan::GetGPUVirtualAddress` | 恒返回 0（Vulkan 没有公共的 buffer GPU 虚拟地址概念）；旧视图类的同名误导实现已随类删除 | 根描述符路径拿不到地址，短期内应明确 Vulkan 不支持 root descriptor |
| N7 | `RHICommandListD3D12.cpp` / `RHICommandListVulKan.cpp` `GraphicsCommandQueue*::SetGraphicsQueueRequirements` | 第一句就是 `if (Info->GetType() != ...)`，`Info == nullptr` 崩在虚调用上；紧接着的 `SafeCast` 判空说明本意要判 | 接口收裸指针，调用方传空即崩 |
| N8 | `SwapChainD3D12.cpp` / `SwapChainVulkan.cpp` `::GetGraphicsQueueRequirements` | 每次调用 `std::make_unique`，而 `TestHelloTriangle` / `TestSwapChain` / `FeiCuiLiuJin` 在帧循环里每帧调一次，随后 `SetGraphicsQueueRequirements` 又整份拷贝 | 一帧一次 new/delete 的纯冗余；结构只有几个字段，生命周期就是本帧 |
| N9 | `RHIInterface.h` `Device::CreateBuffer` | 形参是 `BufferDesc&` 而非 `const BufferDesc&`，后端借机就地改写调用方对象 | 调用方 desc 被静默改大，`const` 语义丢失，无法传临时对象 |
| N13 | `SwapChainVulkan.cpp`（`SwapChainFormat_RHI` 全局） | RHI 格式是可变全局，与 `ChooseSwapSurfaceFormat` 实际选中的 `VkFormat` 无绑定 | 走到"取第一个可用格式"兜底时，image 与 PSO 再次静默错位，sRGB 编解码也会丢 |
| N14 | `RHIVulKan.cpp`（`appInfo.apiVersion`） | 声明 1.2，而 DXC 默认产 SPIR-V 1.6，校验层每次 `vkCreateShaderModule` 报版本不匹配 | 驱动宽容则能出图，严格实现可能创建失败 |
| N16 | `RHIInterface.h::Device`（缺少工厂）、`RHIResource.h::RHITexture`、`RHIDescriptorHeap.h` | 旧的 `DescriptorViewD3D12/VulKan` 与描述符堆 RTV/DSV 占位实现已删除，但目前两端都没有从 `RHITexture` 创建 RTV/DSV 的公共入口与实现；只有交换链内部创建后缓冲 RTV | 离屏渲染目标与深度/模板缓冲建出来也挂不上，3D 深度测试、MRT、离屏渲染链路全部阻塞 |
| N17 | `RHIDescriptorHeap.h`（quota 枚举）、`RHIDescriptorHeapD3D12.cpp` / `RHIDescriptorHeapVulKan.cpp` 的 SRV/UAV 工厂 | `UniformTexelBuffer / StorageTexelBuffer` 配额可以分配槽位，但 SRV/UAV 描述结构没有 Format 字段，工厂遇到 texel 槽位直接拒绝（"texel buffers are not supported yet"） | 枚举/配额对外承诺了 texel buffer，实际不可用；要么补 Format + typed buffer 视图实现，要么暂时从公共配额枚举里拿掉 |

---

## 2. 详细条目

### P1-1 Vulkan 无 root-level CBV/SRV/UAV

D3D12 允许根签名里直接放一个 GPU 虚拟地址的 CBV/SRV/UAV，Vulkan 没有这个概念；`CommandListVK_RootSignature.cpp` 六个函数体全是 `// TODO: Implement this method`，debug 模式只靠 `CHECK_BUFFER_TYPE` 打 warning。叠加 N3（`BufferVulKan::GetGPUVirtualAddress` 恒 0），VK 侧连地址都取不到。

三条出路，按改动量排：

1. **每 root 参数一个极小 descriptor set**：为每个 `RootDescriptor` 参数建 1-binding set layout，绑定时 `vkUpdateDescriptorSets` 写一条再 `vkCmdBindDescriptorSets`；
2. **`VK_KHR_push_descriptors`**：`vkCmdPushDescriptorSetKHR`，零分配，需在 device 创建时启用并给 pipeline layout 加 `PUSH_DESCRIPTOR` 位；
3. **统一降到 table + offset**：Vulkan 侧不需要新原语，但改变上层写法。

建议短期先立约束「Vulkan 后端只保证 descriptor table + 32bit constants」并写进公共头。

### P1-2 描述符表绑定两端都是空实现

`CommandListD3D12::SetDescriptorHeaps`、`SetGraphicsRootDescriptorTable`、`SetComputeRootDescriptorTable` 只有注释 "Descriptor heap / table binding is reworked with the new heap/allocator interface"；Vulkan 同名两个表绑定入口也只有 "Descriptor set binding is reworked with the new pool/allocator interface"。

新描述符模型下，D3D12 需要按 `RHIDescriptorSlot`/`DescriptorRegionD3D12` 把 `ID3D12DescriptorHeap` 绑定给命令列表，并用 `GetGPUHandle(slot)` 得到表起始 GPU handle（同时支持 `offsetInDescriptorsFromTableStart`）；Vulkan 需要在确定 layout 映射后把 `DescriptorHeapVulKan` 的 `VkDescriptorSet` 绑到对应 set index/binding offset。当前所有这些调用都是 no-op，建好的 CBV/SRV/UAV 描述符还无法被 shader 读到。

### P1-7 拓扑类型与 MSAA/tessellation 在 PSO 中写死

D3D12 的 `psoDesc.PrimitiveTopologyType` 恒为 `D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE`，`psoDesc.SampleDesc.Count = 1`；Vulkan 的 `InputAssemblyState.topology` 恒为 `VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST`，`multisampleState.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT`，且 `graphicsInfo.pTessellationState = nullptr`。点列表、线列表、线带、细分补丁全部被当成三角形处理；与 `IASetPrimitiveTopology` 不一致时校验层报错，不报错时结果也是错的。

修法：从 `desc.PrimitiveTopology` 推导拓扑类型（POINT→`POINT`、LINE/LINE_STRIP→`LINE`、TRIANGLE/TRIANGLE_STRIP→`TRIANGLE`、PATCH→`PATCH`）；`PATCH` 需配合 HS/DS 创建 `VkPipelineTessellationStateCreateInfo`（`patchControlPoints`）。MSAA 需要 `GraphicsPipelineStateDesc` 携带 sample count 并在两端传递；D3D12/Vulkan 的 `IASetPrimitiveTopology` 命令级动态切换已可用。

### P1-9 常量缓冲区初始化越界读（两后端同源）

`CreateBuffer` 先按常量缓冲区规则把 `desc.SizeInBytes` 对齐到 256——这一步改的是**引用传入的调用方 desc**；随后又用这个已放大的尺寸 `memcpy` `InitialData`（D3D12 `RHIResourceD3D12.cpp:123`，Vulkan `RHIResourceVulKan.cpp:218`）。调用方只按原尺寸分配，于是最多多读 255 字节，属堆越界读（UB，调试运行时不保证复现）。

修法：进函数先存 `const uint64_t providedBytes = desc.SizeInBytes;`，对齐只用于**资源创建尺寸**；同时把接口改成 `const BufferDesc&`（见 N9）；`memcpy` 用 `providedBytes`，对齐出来的尾部 `memset` 0。两端都要改。

### P1-10 push-constant 合并后仍用旧索引

每个 `RootParameterType::Constants` 参数在**合并前**把自己的下标存进 `slot.PushRangeIndex = temp_pushConstantRanges.size()`，随后 `MergePushConstantRanges` 把同 stageFlags 的 range 合并、重排 offset，绑定时却拿旧下标 `GetPushConstantRange(slot.PushRangeIndex)` 去查新数组；`PushConstantBaseOffset32` 又恒为 0。`CommandListVK_RootSignature.cpp::SetGraphicsRoot32BitConstants / SetComputeRoot32BitConstants` 按这个旧下标写 `vkCmdPushConstants`。

影响：只要有两个及以上 `Constants` 参数（或合并让数组变短），就会取到错误的 range —— `offset`/`size`/`stageFlags` 全错，`vkCmdPushConstants` 写到错误偏移甚至越界，常量互相覆盖。

修法：`MergePushConstantRanges` 返回时同步产出「旧下标 →（新下标, 新内偏移）」映射，回写每个 slot；不要长期保存临时下标。

### P1-12 Buffer SRV 的 descriptor type 与 usage 不匹配

`ToVulkanBufferUsageFlags` 对 `ShaderResource` 只加 `VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT`，没有 `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`；而 `DescriptorHeapVulKan::WriteBufferDescriptor` 对 `StorageBuffer` 槽位写的是 `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`。`STORAGE_BUFFER` 要求 buffer 带 `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`：校验层会报 `VUID-VkWriteDescriptorSet-descriptorType-00330` 一类错误，不开校验层则是"绑上了但读不到/读垃圾"。

现有 `TestDescriptorViewCreation` 的 raw/structured buffer 同时带了 `ShaderResource | UnorderedAccess`，`UnorderedAccess` 会补上 `STORAGE_BUFFER_BIT`，所以单测暂时掩盖了这个问题；仅 `ShaderResource` 的 buffer 会暴露。

修法二选一：(a) 保持 `STORAGE_BUFFER` 语义，给 `ShaderResource` 补 `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`；(b) 若约定 ShaderResource 是 texel buffer，则 SRV 改写成 `UNIFORM_TEXEL_BUFFER` 并配 `VkBufferView`（同时需要 `ShaderResourceViewDesc.Format`）。建议在 `BufferBindFlag` 注释里写死约定。

### P1-14 D3D12 `CopyResource` 无类型校验

`CommandListD3D12::CopyResource` 两个参数都被 `static_cast<BufferD3D12*>` 再取 `GetResource()`，没有类型判断。传纹理进去就是按错误的类型解释内存，UB。

修法：先判 `RHIResourceType` 分派到 Buffer / Texture 分支（纹理分支顺带就是上传通路要补的一半），或在入口拒绝不支持的类型。

### P1-17 D3D12 CB 对齐判断用相等

`DeviceD3D12::CreateBuffer` 的 `isConstantBuffer` 写的是 `flag == BufferBindFlag::ConstantBuffer`，组合标志（如 `ConstantBuffer | ShaderResource`）会漏，CBV 因此无效。Vulkan 侧用的是 `EnumHasAnyFlags`，是对的。

修法：改成 `EnumHasAnyFlags(flag, BufferBindFlag::ConstantBuffer)`，或复用 `ToD3D12ResourceFlags` 里的同名判断逻辑。

### P1-19 SPIR-V 反射把 push constant 当普通 descriptor

`RHISPIRVGenerationReflection.cpp` 的 push constant 循环读 `DecorationDescriptorSet` / `DecorationBinding` 并 `resourcesBySet[res.set].push_back(res)`。push constant 按 SPIR-V 规范**没有** set/binding decoration，`get_decoration` 落到默认 0 → 被塞进 set 0，和真实资源撞号。

影响：上层按 set/binding 找资源会命中错条目（把 CB 认成 push constant），D3D12 侧生成的根签名参数也会多出一组假资源。

修法：push constant 走独立类别（`reflection.pushConstants`），只取 `type_id` 的 `declared_struct_size` 和成员偏移，不进 `resourcesBySet`。

### P1-20 Vulkan 描述符堆与根签名各自维护一套 descriptor set layout

`DescriptorHeapVulKan` 构造函数按配额表建一个 `VkDescriptorSetLayout`：每个出现的配额类型占一个 binding（binding 序号按类型顺序从 0 递增），`descriptorCount` 为该类型配额，并从这个 layout 分配**一个**全局 `VkDescriptorSet`。

与此同时，`RHIRootSignatureVulKan::Initialize` 为每个 `DescriptorTable` 根参数单独建 `VkDescriptorSetLayout`：binding 号来自 `range.ShaderRegister`，descriptorType 来自 `range.RangeType`，`stageFlags` 来自参数可见性；这些 layout 被直接传给 `VkPipelineLayoutCreateInfo::pSetLayouts`。

两套 layout 的 binding 编号、数量、顺序和可见性都不一致，`DescriptorHeapVulKan` 的 set 目前也不是按根签名 layout 分配的。在 P1-2 的表绑定接线之前，必须先确定统一方案：要么根签名的 `DescriptorTable` 不再自建 layout，而是从描述符堆的 set layout 选取/组合；要么描述符堆按根签名 layout 分配 set（可能每帧/每表多 set），并让 `RHIDescriptorSlot` 的 `Type/Index` 映射到对应 binding/array element。

### P2-3 D3D12 fence 记账时序错位

`ExecuteCommandLists` 里写 `m_FrameFenceValues[m_CurrentFrameIndex] = m_CurrentFenceValue`，但槽号要到 `EndFrame` 才换成 `imageIndex`（`m_CurrentFrameIndex = m_Requirements.imageIndex`）。能跑（每帧覆盖写），但 `m_FrameFenceValues[i]` 的语义变成"i 槽上一次提交的值"，与 `BeginFrame` 读的槽错开一帧；以后把 `BeginFrame` 改成更严格的等待策略就会变成偶发 hang。

修法：`AcquireNextImage` 之后立刻 `m_CurrentFrameIndex = imageIndex`，`ExecuteCommandLists` 里再写本帧 fence 值。

### P2-4 资源创建内部同步等待 GPU

两端 `CreateBuffer` 带 `InitialData` 时都是「建 staging → 录拷贝 → 提交 → `WaitForGPU()`」：D3D12 在 `RHIResourceD3D12.cpp` 里调 `m_CopyQueue->WaitForGPU()`，Vulkan 在 `RHIResourceVulKan.cpp` 里调 `GetBasicCommandQueue(RHICmdType::Copy)->WaitForGPU()`。加载期每建一个大 buffer 就全局串行一次。

修法：拆两段——`CreateBuffer` 只建资源并返回上传请求句柄，拷贝在帧内统一的 upload pass 里批量录进同一个 copy command list，帧末一次等 fence（staging ring + deferred upload）。

### P2-7 交换链 Present 侧不自愈

`Resize` 路径两侧都有：VK 在 `AcquireNextImage` 遇 `OUT_OF_DATE` 时 `vkDeviceWaitIdle` → 重建链与视图，D3D12 由测试的 `WM_SIZE` 触发。

仍缺的是 **Present 侧**：VK `GraphicsCommandQueueVulKan::Present` 对 `VK_ERROR_OUT_OF_DATE_KHR` / `VK_SUBOPTIMAL_KHR` 只打 `WarningCapture`；D3D12 `GraphicsCommandQueueD3D12::Present` 只识别 `DEVICE_REMOVED/RESET`，对 `DXGI_ERROR_OUT_OF_DATE` / `DXGI_STATUS_OCCLUDED` 无处理。

修法：Present 返回过期/遮挡时走与 `Resize` 相同的重建路径——等 GPU 空闲 → 销毁 RTV 包装（不销毁 swapchain 拥有的 image）→ 建新链 → 重新取 image + 建 view。

### P2-8 命令缓冲不复用

`DeviceVulKan::CreateCommandList` 每次调用都 `vkAllocateCommandBuffers(count=1)`。`CommandPoolVulKan` 析构会 `vkDestroyCommandPool` 连带回收，不会真泄漏，但调用方按帧新建时分配开销白付。

现状已有改善：命令池改成每帧 `vkResetCommandPool` 整池重置，`ONE_TIME_SUBMIT` 也已移除，测试按后缓冲预建、逐帧重录复用同一批 list。

修法：把"按 pool 预分配固定数量 primary buffer、循环使用"下沉到 Device 层，调用方不必自己维护这批 list。

### P2-10 / P2-11 关闭顺序

- VK：`DeviceVulKan::Shutdown` 先 reset 描述符堆、再 reset 3 个队列，之后才 `vkDeviceWaitIdle`——已提交命令仍可能引用这些 set 时被销毁；
- D3D12：`DeviceD3D12::Shutdown` 先 reset 描述符堆与 3 个队列，等待发生在 `GraphicsCommandQueueD3D12::~GraphicsCommandQueueD3D12` 里——堆先于 GPU 完成销毁，同步责任错位。

修法：`Shutdown` 开头显式 `WaitForGPU()`（VK 用 `vkDeviceWaitIdle`），再销毁堆与队列。

### P2-12 根签名 range 数组泄漏

`RHIRootSignatureD3D12.cpp::TranslateRanges` 里 `new D3D12_DESCRIPTOR_RANGE[count]`，全文件无 `delete[]`（`Initialize` 的 `rootParam.DescriptorTable.pDescriptorRanges = TranslateRanges(...)`）。D3D12 的序列化是立即拷贝、不持有指针，可以安全释放。

修法：`std::vector<D3D12_DESCRIPTOR_RANGE>` 或 `unique_ptr<T[]>`。

### P2-13 D3D12 Upload / Readback 写入范围仍缺

`BufferD3D12::Unmap` 对所有非 Default 内存都传 `D3D12_RANGE writeRange(0, 0)`；Readback 的读取范围在 `Map` 里处理（符合纯读取用法），但 Upload 也报零字节写入，CPU 写入范围无法如实交给驱动。后续应记录实际 Map 范围或在公共层提供范围参数（见接口调整方案第 7 节）。

### P2-15 JobSystem 遗弃任务

`JobSystem::Uninstall` 置 `running=false` 后 join；`WorkerLoop` 的 `while(running)` 使工作线程最多再跑 1 个任务就退出，队列剩余无人消费。而 `Wait` 是 `while(counter>0) { TryRunOne(); else yield(); }` → **无限 yield 空转**。

修法：`Uninstall` 里先 `running=false` 阻止新任务入队，再循环 `TryRunOne()` 排空队列，最后 join。

### P2-16 ScheduleBatch 持锁调工厂

`ScheduleBatch` 在 `lock_guard` 作用域内执行 `factory(i)`。工厂里再 `Schedule` 就是重入非递归锁 → 死锁。

修法：先在锁外把 `count` 个 `JobFn` 生成到局部 vector，再进锁批量 `push` 并一次性 `notify_all`。

### P3-1 平台宏定义在 include 之后

`VK_USE_PLATFORM_WIN32_KHR` / `VK_USE_PLATFORM_WAYLAND_KHR` 在 `#include <vulkan/vulkan.h>` 之后才 `#define`（`RHIVulKan.h` 等）。现状靠显式 include `vulkan_win32.h` / `vulkan_wayland.h` 兜住，能编过；但 `vulkan.h` 自身的平台分支没被启用，换个 TU 顺序仍可能出问题。

修法：移到 `VulKanRHI/CMakeLists.txt`：

```cmake
target_compile_definitions(VulKanRHI PRIVATE VK_USE_PLATFORM_WIN32_KHR VULKANRHI_EXPORTS)
```

### P3-2 静默早退与抛异常混用

`CommandListVK_*` 里大量 `if (...) return;` 的静默早退，同时又混用 `ThrowErrorMessage`。静默早退在 release 下永远不报，是这批 P0/P1 能藏这么久的原因。建议统一：debug 下全部 `ThrowErrorMessage`，release 下至少 `Core::ErrorCapture`。

### P3-4 测试断言不说明原因

`TestHelloTriangle` 里 `CreateGraphicsPipelineState` 之后紧接 `ASSERT_TRUE(graphicsPSO && graphicsPSO->IsValid())`，断言与后端能力耦合，失败时不给可读原因。建议对 `IsValid()` 为 false 的情况单独打一条"后端起不来 + 具体后端"的信息。

### N16 离屏 RTV/DSV 创建入口缺失（重构后待重做）

旧实现中 `DescriptorViewD3D12.cpp` / `DescriptorViewVulKan.cpp` 的 `CreateRTVHeapDescriptorView` / `CreateDSVHeapDescriptorView` 与描述符堆里的 RTV/DSV 占位函数随 2026-12 的描述符重构被删除（公共 `RHIDescriptorHeap` 只保留 CBV/SRV/UAV/Sampler 四个工厂）。目前公共 `Device` 没有 `CreateRenderTargetView / CreateDepthStencilView` 一类接口，只有 `SwapChain` 内部为后缓冲建 `RenderTargetViewD3D12 / RenderTargetViewVulKan`。

影响：`RHIRenderingDesc::DepthStencil`、`ClearDepthStencilView`、`BeginRendering` 的深度分支在两端都已有消费者，但没有办法从一张 `RHITexture` 得到 `RHIRenderTargetView*` / `RHIDepthStencilView*`。离屏 RT、深度测试、MRT、后处理链路全部无法使用。

修法：在公共层补"从纹理创建 RTV/DSV"的工厂（建议参数带 mip/layer/format/aspect，能复用后续的 `TextureViewDesc`）；D3D12 用 `CreateRenderTargetView` / `CreateDepthStencilView` 写到描述符槽，Vulkan 建 `VkImageView`（颜色用 `COLOR_BIT`，深度/模板用 `GetImageAspectMask`，D24S8/D32S8 要带 `STENCIL_BIT`），并同步补视图销毁/槽位回收。

### N17 texel buffer 配额与工厂能力不一致

`RHIDescriptorQuotaType` 包含 `UniformTexelBuffer` / `StorageTexelBuffer`，`AllocateSlot` 可以正常分配；但 `ShaderResourceViewDesc` / `UnorderedAccessViewDesc` 没有 `Format` 字段，D3D12/Vulkan 的 `CreateShaderResourceView` / `CreateUnorderedAccessView` 在槽位类型校验阶段就拒绝 texel buffer 槽位（测试中有 `SRV rejects a texel buffer slot (texel buffers are not supported yet)`）。

结果：公共接口对外暴露了 texel buffer 配额，调用方分配后却无法创建视图。要么补齐 `Format` 字段 + D3D12 typed buffer / Vulkan `VkBufferView` + `UNIFORM_TEXEL_BUFFER` / `STORAGE_TEXEL_BUFFER` 实现，要么暂时把这两个枚举从公共配额里去掉/标注为保留。

---

## 3. 建议修复顺序

0. **描述符绑定接线（P1-20 → P1-2 → P1-1/P1-12）**：先定 Vulkan 描述符堆 set layout 与根签名 per-table layout 的统一方案，再补 D3D12 `SetDescriptorHeaps` + 两端 `Set*RootDescriptorTable`；同时决定 Vulkan root descriptor 的长期方案（推荐先立「Vulkan 只支持 table + push constant」约束）；顺手修 `ToVulkanBufferUsageFlags` 的 `STORAGE_BUFFER_BIT`（P1-12）。这是让纹理/采样器/常量表真正生效的前置。
1. **离屏 RTV/DSV（N16）+ 深度/附件格式**：按新描述符体系重做 RTV/DSV 工厂，补 `RHIRenderingDesc` 附件格式与 PSO 校验，配深度清除/深度测试用例。
2. **内存安全与正确性（不依赖新功能，可以并行修）**：P1-9（CB 对齐后越界读，两端）、N9（`CreateBuffer` 收 `const`）、P1-14（D3D12 `CopyResource` 类型校验）、P1-17（CB flag）、P2-12（range 泄漏）、P2-15 / P2-16（JobSystem）。
3. **P1-10 / P1-19**：push-constant 索引与 SPIR-V 反射分类，都是"绑定看起来成功但值不对"的隐蔽错误，做多参数/多资源场景前必须修。
4. **P1-7 + 纹理上传**：PSO 拓扑/采样数/tessellation 状态收尾；再补 `CopyBufferToTexture` + staging + 布局屏障，才能做两后端采样一致的测试。
5. **P2-3 / P2-4 / P2-7 / P2-8 / P2-10 / P2-11 / P2-13**：同步记账、上传批处理、Present 自愈、命令缓冲复用、关闭顺序与 Map 范围。
6. **P3 工程项与 N17 二选一**：构建宏顺序、错误上报统一、测试断言可读性，以及 texel buffer 是补齐还是从配额移除。

---

## 4. 待验收

只留尚未满足的判据。

- [ ] 一个 PSO 带两个 descriptor table（第二个带非零偏移），两端能绑对并在 shader 中读到正确数据（P1-20 / P1-2 / P1-1）
- [ ] Vulkan 仅带 `ShaderResource` 的 buffer 绑定 SRV 时无 usage/descriptor 校验错误（P1-12）
- [ ] 一个 PSO 带 2 个 Constants 参数（同 stageFlags 触发合并），两个常量都读到正确值（P1-10）
- [ ] ASan 下创建 256 对齐的 CB，无越界读告警（P1-9）
- [ ] 创建一个离屏颜色 RT 与深度缓冲，清成已知值后两端读回一致（N16）
- [ ] 「关背面剔除 + 开 alpha blend + 开深度测试」用例两后端出图一致（N16 + P1-7）
- [ ] 点/线/patch 拓扑与 MSAA 管线创建通过两端校验层（P1-7）
- [ ] 纹理 + 采样器用例：上传像素后两后端采样结果一致，VK 侧无 descriptor 相关 error（需绑定 + 上传）
- [ ] 改窗口尺寸连续 20 次不崩、不出 `OUT_OF_DATE` 死循环（P2-7 的 Present 侧）
- [ ] 创建 100 个 buffer 的耗时：只发生 1 次 GPU 往返（P2-4）
- [ ] `JobSystem::Uninstall` 后队列已排空，无 `Wait` 空转（P2-15）；`ScheduleBatch` 内工厂再 `Schedule` 不死锁（P2-16）
- [ ] `BufferDesc` / `TextureDesc` 全程 `const`，能传临时对象（N9 / P1-9）
- [ ] texel buffer 配额要么可用（Format + BufferView/typed buffer），要么从公共枚举移除（N17）

---

## 5. 审查范围与假设

**已逐行读过（2026-12-21 复核涉及项）**：`RHI` 公共层（`RHIInterface.h`、`RHIDescriptorHeap.h`、`RHIDescriptorView.h`、`RHIResource.h`、`RHICommandList.h`、`RHIRootSignature.h`、`RHIPipelineState.h`、`Common/RHIDefinitions.h`、`RHILoader.cpp`、`RHIPlatformDetection.cpp`、`RHIShaderCompiler/RHISPIRVGenerationReflection.cpp`）；`D3D12RHI` 与 `VulKanRHI` 的 `RHIDescriptorHeap*.cpp/.h`、两端 `CommandList*_RootSignature.cpp`、`RHIResource*.cpp`、`RHIRootSignature*.cpp`、`RHIPipelineState*.cpp`、`RHICommandList*.cpp`、`RHID3D12.cpp`、`RHIVulKan.cpp`、`SwapChainD3D12.cpp`、`SwapChainVulkan.cpp`；`Core` 的 `JobSystem.cpp`；`Tests` 的六个测试目标。

**未展开**：`Core` 其余部分（日志捕获、断言宏、`SubsystemControl`）、`SPIRV-Cross` 与 `DirectXShaderCompiler` 第三方、`SingleHeaderInit*`、`ThirdParty` 全部。

**假设**：

- Vulkan SDK 需自行安装（仓库不再包含 `ThirdParty/VulkanSdk`）；Debug 运行还要求可用的 `VK_LAYER_KHRONOS_validation`。
- 清单以源码回读为准；2026-12-21 在 Debug 与 Release 下运行全部 6 个测试程序（`TestBufferCopy`、`TestTextureCreate`、`TestHelloTriangle`、`TestShaderCompile`、`TestSwapChain`、`TestResourceDescriptorRootSig`）均通过；`TestResourceDescriptorRootSig` 覆盖 D3D12 与 Vulkan 两个后端。
- 未对 12-14 之后未改动且未重新逐行检查的条目（如 P2-15/P2-16、P3-4）做行为变更推断，它们按复核时的源码状态保留。