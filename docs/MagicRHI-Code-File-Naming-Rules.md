# MagicRHI Code File Naming Rules

## 中文版

| 文件类别 | 命名规则 | 示例 |
|---|---|---|
| 前缀约定 | `RHI` 仅用于公共接口和跨后端核心类型；后端实现不加 `RHI` 前缀，统一使用后端后缀 `D3D12` / `Vulkan` | `RHIResource.h`、`ResourceD3D12.cpp` |
| RHI 公共接口/核心实现 | `RHI<类型>.h/.cpp` | `RHIResource.h`、`RHICommandList.cpp` |
| 后端类型实现 | `<类型><后端>.h/.cpp` | `CommandListD3D12.h/.cpp`、`ResourceVulkan.h/.cpp` |
| Device 创建工厂分片 | `Create<资源类型><后端>.cpp` | `CreateResourceD3D12.cpp`、`CreateViewVulkan.cpp` |
| CommandList 功能分片 | `CommandList<后端>_<功能>.cpp` | `CommandListD3D12_Clear.cpp`、`CommandListVulkan_Draw.cpp` |
| 后端模块入口 | `<后端>RHI.cpp` | `D3D12RHI.cpp`、`VulkanRHI.cpp` |
| 后端辅助/适配文件 | `<职责><后端>.h/.cpp` | `SwapChainD3D12.cpp`、`ShaderCompilerBackendVulkan.cpp` |
| 第三方库实现文件 | `<库名>Implementation<后端>.cpp` | `VmaImplementationVulkan.cpp` |

## English Version

| File category | Naming rule | Example |
|---|---|---|
| Prefix convention | Use the `RHI` prefix only for public interfaces and cross-backend core types. Backend implementations omit `RHI` and use the backend suffix `D3D12` / `Vulkan`. | `RHIResource.h`, `ResourceD3D12.cpp` |
| RHI public interfaces / core implementation | `RHI<Type>.h/.cpp` | `RHIResource.h`, `RHICommandList.cpp` |
| Backend type implementation | `<Type><Backend>.h/.cpp` | `CommandListD3D12.h/.cpp`, `ResourceVulkan.h/.cpp` |
| Device factory partials | `Create<ResourceType><Backend>.cpp` | `CreateResourceD3D12.cpp`, `CreateViewVulkan.cpp` |
| CommandList feature partials | `CommandList<Backend>_<Feature>.cpp` | `CommandListD3D12_Clear.cpp`, `CommandListVulkan_Draw.cpp` |
| Backend module entry | `<Backend>RHI.cpp` | `D3D12RHI.cpp`, `VulkanRHI.cpp` |
| Backend helper/adapter files | `<Responsibility><Backend>.h/.cpp` | `SwapChainD3D12.cpp`, `ShaderCompilerBackendVulkan.cpp` |
| Third-party library implementation | `<Library>Implementation<Backend>.cpp` | `VmaImplementationVulkan.cpp` |