#include "RHICommandListD3D12.h"
#include "CoreMinimal.h"
#include "RHID3D12.h"

#define MAKE_D3D12_COMMAND_LISTS(_d3dCmdLists,cmdLists)                                 \
    ([&]() {                                                                            \
        _d3dCmdLists.reserve((cmdLists).size());                                        \
        for (const auto& _cmdList : (cmdLists)) {                                       \
            auto _dx12CmdList = std::static_pointer_cast<CommandListD3D12>(_cmdList);   \
            if (_dx12CmdList) {                                                         \
                _d3dCmdLists.push_back(_dx12CmdList->GetCommandList());                 \
            }                                                                           \
        }                                                                               \
        return _d3dCmdLists;                                                            \
    })()

namespace RHI
{
    namespace
    {
        [[nodiscard]] static ComPtr<ID3D12GraphicsCommandList> CreateLevelCommandList(
            ID3D12Device* pDevice,
            D3D12_COMMAND_LIST_TYPE d3dType,
            ID3D12CommandAllocator* pAllocator,
            FeatureLevel featureLevel)
        {
            // 0=NOT, 1=BASE, 2=接口1, 3=接口2, 4=接口4
            static int s_MaxSupportedVersion = 0;

            auto ProbeVersion = [&](auto&& pProbeList, int version) -> bool
            {
                HRESULT hr = pDevice->CreateCommandList(
                    0, d3dType, pAllocator, nullptr,
                    IID_PPV_ARGS(&pProbeList));
                if (SUCCEEDED(hr))
                {
                    s_MaxSupportedVersion = version;
                    pProbeList.Reset();
                    return true;
                }
                return false;
            };

            if (s_MaxSupportedVersion == 0)
            {
                if (featureLevel >= FeatureLevel::D3D12_12_2)
                {
                    ComPtr<ID3D12GraphicsCommandList4> pCmdList4;
                    ProbeVersion(pCmdList4, 4);
                }

                if (s_MaxSupportedVersion == 0 && featureLevel >= FeatureLevel::D3D12_12_0)
                {
                    ComPtr<ID3D12GraphicsCommandList2> pCmdList2;
                    ProbeVersion(pCmdList2, 3);
                }

                if (s_MaxSupportedVersion == 0 && featureLevel >= FeatureLevel::D3D12_11_0)
                {
                    ComPtr<ID3D12GraphicsCommandList1> pCmdList1;
                    ProbeVersion(pCmdList1, 2);
                }
                if (s_MaxSupportedVersion == 0)
                {
                    s_MaxSupportedVersion = 1;
                }
            }

            switch (s_MaxSupportedVersion)
            {
                case 4:
                {
                    ComPtr<ID3D12GraphicsCommandList4> pCmdList4;
                    ThrowIfFailed(pDevice->CreateCommandList(
                        0, d3dType, pAllocator, nullptr,
                        IID_PPV_ARGS(&pCmdList4)));
                    return pCmdList4;
                }
                case 3:
                {
                    ComPtr<ID3D12GraphicsCommandList2> pCmdList2;
                    ThrowIfFailed(pDevice->CreateCommandList(
                        0, d3dType, pAllocator, nullptr,
                        IID_PPV_ARGS(&pCmdList2)));
                    return pCmdList2;
                }
                case 2:
                {
                    ComPtr<ID3D12GraphicsCommandList1> pCmdList1;
                    ThrowIfFailed(pDevice->CreateCommandList(
                        0, d3dType, pAllocator, nullptr,
                        IID_PPV_ARGS(&pCmdList1)));
                    return pCmdList1;
                }
                default:
                {
                    ComPtr<ID3D12GraphicsCommandList> pCmdList;
                    ThrowIfFailed(pDevice->CreateCommandList(
                        0, d3dType, pAllocator, nullptr,
                        IID_PPV_ARGS(&pCmdList)));
                    return pCmdList;
                }
            }
        }

        D3D12_COMMAND_LIST_TYPE ConvertRHICmdTypeToD3D12(RHICmdType type)
        {
            switch (type)
            {
            case RHICmdType::Graphics:
                return D3D12_COMMAND_LIST_TYPE_DIRECT;
            case RHICmdType::Compute:
                return D3D12_COMMAND_LIST_TYPE_COMPUTE;
            case RHICmdType::Copy:
                return D3D12_COMMAND_LIST_TYPE_COPY;
            default:
#if RHI_ENABLE_DEBUG_INFO
                // Throw an exception if in debug mode
                ThrowErrorMessage("Invalid RHICmdType");
#endif
                return static_cast<D3D12_COMMAND_LIST_TYPE>(-1);
            }
        }
    }

    // ===========================================================================
    // Create command dispatcher
    std::shared_ptr<RHICommandPool> DeviceD3D12::CreateCommandPool(RHICmdType type)
    {
        D3D12_COMMAND_LIST_TYPE d3dType = ConvertRHICmdTypeToD3D12(type);

        // Create command allocator this is the only interface that has no version 1，2，3 etc
        ComPtr<ID3D12CommandAllocator> pAllocator;
        ThrowIfFailed(m_pDevice->CreateCommandAllocator(d3dType, IID_PPV_ARGS(&pAllocator)));
        return std::make_shared<CommandPoolD3D12>(type, pAllocator.Get());
    }
    
    std::shared_ptr<RHICommandList> DeviceD3D12::CreateCommandList(std::shared_ptr<RHICommandPool>& pool)
    {
        CommandPoolD3D12* pPool = SafeCast<CommandPoolD3D12>(pool.get());
        if (pPool == nullptr) {
            ThrowErrorMessage("CommandPoolD3D12 is nullptr");
            return nullptr;
        }
        RHICmdType type = pPool->GetCmdType();
        D3D12_COMMAND_LIST_TYPE d3dType = ConvertRHICmdTypeToD3D12(type);
    
        // Create command list
        ComPtr<ID3D12GraphicsCommandList> pCmdList = CreateLevelCommandList(
            m_pDevice.Get(),
            d3dType,
            pPool->GetCommandAllocator(),
            GetFeatureLevel()
        );

        // Initial state is closed
        ThrowIfFailed(pCmdList->Close());
    
        // Create RHI wrapper object
        return std::make_shared<CommandListD3D12>(pPool, pCmdList.Get());
    }
    // ===========================================================================

    // reset command pool memory
    void CommandPoolD3D12::Reset() const
    {
        ThrowIfFailed(m_pCommandAllocator->Reset());
    }

    // reset command list
    void CommandListD3D12::BeginRecording()
    {
        CommandPoolD3D12* pCmdPool = SafeCast<CommandPoolD3D12>(m_pCommandPool);
        if (pCmdPool == nullptr) {
#if RHI_ENABLE_DEBUG_INFO
            ThrowErrorMessage("CommandPoolD3D12 is nullptr");
#endif
            return;
        }
        // Check if recording is already in progress
        if (pCmdPool->IsRecording()) 
            ThrowErrorMessage("CommandListD3D12: BeginRecording() was called multiple times, be careful not to use multithreading");
        // Set is recording to true
        pCmdPool->SetIsRecording(true);

        // Reset command list (We don't allow replacing the allocator for the sake of consistency)
        ThrowIfFailed(m_pCommandList->Reset(pCmdPool->GetCommandAllocator(), nullptr));
    }

    void CommandListD3D12::EndRecording()
    {
        ThrowIfFailed(m_pCommandList->Close());
        // Set is recording to false
        m_pCommandPool->SetIsRecording(false);
    }

    // ============================================================ GraphicsCommandQueueVulKan

    GraphicsCommandQueueD3D12::~GraphicsCommandQueueD3D12()
    {
        try
        {
            WaitForGPU();
        }
        catch (const std::exception& exception)
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Graphics queue shutdown wait failed: " + std::string(exception.what()));
        }
        catch (...)
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Graphics queue shutdown wait failed with an unknown exception");
        }

        if (m_fenceEvent && !CloseHandle(m_fenceEvent))
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Failed to close graphics queue fence event. Win32 error: " + std::to_string(GetLastError()));
        }
    }

    void GraphicsCommandQueueD3D12::ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>>& cmdLists)
    {
        if (cmdLists.empty())
            return;

        if (!m_FrameActive)
        {
            ThrowErrorMessage("[D3D12RHI] Graphics ExecuteCommandLists was called outside of an active frame. "
                              "Call BeginFrame() before submission and EndFrame() after the frame is done.");
        }

        std::vector<ID3D12CommandList*> d3dCmdLists;
        MAKE_D3D12_COMMAND_LISTS(d3dCmdLists,cmdLists);
        m_pCommandQueue->ExecuteCommandLists((UINT)d3dCmdLists.size(), d3dCmdLists.data());

        // Gradually raise our expectations
        m_CurrentFenceValue++;
        // Record the global value for the current frame
        m_FrameFenceValues[m_CurrentFrameIndex] = m_CurrentFenceValue;
        // Tell the queue to update the value of m_Fence to m_CurrentFenceValue after execution is complete
        if (FAILED(m_pCommandQueue->Signal(m_Fence.Get(), m_CurrentFenceValue))) {
            ThrowErrorMessage("Failed to signal fence");
        }
    } 

    void GraphicsCommandQueueD3D12::BeginFrame()
    {
        // Wait for the last submission of the current frame to finish
        // to prevent the CPU from overwriting BackBuffer resources that the GPU is using
        UINT64 expectedValue = m_FrameFenceValues[m_CurrentFrameIndex];
        if (m_Fence->GetCompletedValue() < expectedValue)
        {
            ThrowIfFailed(m_Fence->SetEventOnCompletion(expectedValue, m_fenceEvent));
            WaitForSingleObject(m_fenceEvent, INFINITE);
        }

        m_FrameActive = true;
    }
    
    void GraphicsCommandQueueD3D12::EndFrame()
    {
        // We just use the image index given by the swap chain.
        m_CurrentFrameIndex = m_Requirements.imageIndex;

        m_FrameActive = false;
    }

    void GraphicsCommandQueueD3D12::Present() 
    {
        IDXGISwapChain1* nativeSwapChain = m_Requirements.SwapChain;

        // DXGI_PRESENT_ALLOW_TEARING is only legal together with syncInterval 0, and only means
        // anything when the chain was created with the matching flag.
        UINT syncInterval = m_Requirements.VSync ? 1 : 0; // 0 = No VSync (immediate), 1 = VSync
        UINT presentFlags = (!m_Requirements.VSync && m_Requirements.AllowTearing) ? DXGI_PRESENT_ALLOW_TEARING : 0;
        HRESULT hr = nativeSwapChain->Present(syncInterval, presentFlags);

        if (FAILED(hr))
        {
            // Check if the swap chain needs to be rebuilt
            if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) 
            {
                Core::WarningCapture::Capture("Device removed or reset!");
            }
            else 
            {
                ThrowErrorMessage("Present failed!");
            }
        }
    }

    void GraphicsCommandQueueD3D12::WaitForGPU()
    {
        // Wait for the GPU to completely finish all commands
        m_CurrentFenceValue++;
        ThrowIfFailed (m_pCommandQueue->Signal (m_Fence.Get (), m_CurrentFenceValue));

        if (m_Fence->GetCompletedValue () < m_CurrentFenceValue)
        {
            ThrowIfFailed (m_Fence->SetEventOnCompletion (m_CurrentFenceValue, m_fenceEvent));
            WaitForSingleObject (m_fenceEvent, INFINITE);
        }
    }
    
    void GraphicsCommandQueueD3D12::SetGraphicsQueueRequirements(GraphicsQueueRequirements* Info) 
    {
        if(Info->GetType() != RHIType::D3D12) {
            ThrowErrorMessage("GraphicsQueueRequirements is not of type GraphicsQueueRequirementsD3D12");
            return;
        }

        GraphicsQueueRequirementsD3D12* pInfo = SafeCast<GraphicsQueueRequirementsD3D12>(Info);
        if (!pInfo) {
            ThrowErrorMessage("GraphicsQueueRequirementsD3D12 is nullptr");
            return;
        }

        // copy the requirements to the member variable
        m_Requirements = *pInfo;
    }

    void GraphicsCommandQueueD3D12::ResetCommandPoolMemory(const RHICommandPool* cmdPool)
    {
        if (!cmdPool)
        {
            ThrowErrorMessage("CommandQueueD3D12: cmdPool is null");return;
        }
        cmdPool->Reset();
    }

    bool GraphicsCommandQueueD3D12::GetTimestampFrequency(uint64_t* frequency)
    {
        return SUCCEEDED(m_pCommandQueue->GetTimestampFrequency(frequency));
    }

    uint64_t GraphicsCommandQueueD3D12::GetFrameIndex() const
    {
        return m_CurrentFrameIndex;
    }

    // ============================================================ ComputeCommandQueueD3D12

    ComputeCommandQueueD3D12::~ComputeCommandQueueD3D12()
    {
        try
        {
            WaitForGPU();
        }
        catch (const std::exception& exception)
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Compute queue shutdown wait failed: " + std::string(exception.what()));
        }
        catch (...)
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Compute queue shutdown wait failed with an unknown exception");
        }

        if (m_fenceEvent && !CloseHandle(m_fenceEvent))
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Failed to close compute queue fence event. Win32 error: " + std::to_string(GetLastError()));
        }
    }

    void ComputeCommandQueueD3D12::ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>> &cmdLists) 
    {
        std::vector<ID3D12CommandList*> d3dCmdLists;
        MAKE_D3D12_COMMAND_LISTS(d3dCmdLists,cmdLists);
        m_pCommandQueue->ExecuteCommandLists((UINT)d3dCmdLists.size(), d3dCmdLists.data());

        // Gradually raise our expectations
        m_CurrentFenceValue++;
        // Tell the queue to update the value of m_Fence to m_CurrentFenceValue after execution is complete
        if (FAILED(m_pCommandQueue->Signal(m_Fence.Get(), m_CurrentFenceValue))) {
            ThrowErrorMessage("Failed to signal fence");
        }
    }

    void ComputeCommandQueueD3D12::WaitForGPU() {
      // Check the current value of the fence to see if it's already >= the
      // value we last submitted
      if (m_Fence->GetCompletedValue() < m_CurrentFenceValue) {
        if (FAILED(m_Fence->SetEventOnCompletion(m_CurrentFenceValue,
                                                 m_fenceEvent))) {
          ThrowErrorMessage("Failed to set fence event");
        }
        // The CPU goes into sleep mode until the alarm goes off (INFINITE means
        // wait indefinitely)
        WaitForSingleObject(m_fenceEvent, INFINITE);
      }
    }

    bool ComputeCommandQueueD3D12::GetTimestampFrequency(uint64_t *frequency) {
      return SUCCEEDED(m_pCommandQueue->GetTimestampFrequency(frequency));
    }

    // ============================================================ CopyCommandQueueD3D12

    CopyCommandQueueD3D12::~CopyCommandQueueD3D12()
    {
        try
        {
            WaitForGPU();
        }
        catch (const std::exception& exception)
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Copy queue shutdown wait failed: " + std::string(exception.what()));
        }
        catch (...)
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Copy queue shutdown wait failed with an unknown exception");
        }

        if (m_fenceEvent && !CloseHandle(m_fenceEvent))
        {
            Core::ErrorCapture::Capture("[D3D12RHI] Failed to close copy queue fence event. Win32 error: " + std::to_string(GetLastError()));
        }
    }

    void CopyCommandQueueD3D12::ExecuteCommandLists(const std::vector<std::shared_ptr<RHICommandList>> &cmdLists) 
    {
        std::vector<ID3D12CommandList*> d3dCmdLists;
        MAKE_D3D12_COMMAND_LISTS(d3dCmdLists,cmdLists);
        m_pCommandQueue->ExecuteCommandLists((UINT)d3dCmdLists.size(), d3dCmdLists.data());

        // Gradually raise our expectations
        m_CurrentFenceValue++;
        // Tell the queue to update the value of m_Fence to m_CurrentFenceValue after execution is complete
        if (FAILED(m_pCommandQueue->Signal(m_Fence.Get(), m_CurrentFenceValue))) {
            ThrowErrorMessage("Failed to signal fence");
        }
    }
    
    void CopyCommandQueueD3D12::WaitForGPU() {
      // Check the current value of the fence to see if it's already >= the
      // value we last submitted
      if (m_Fence->GetCompletedValue() < m_CurrentFenceValue) {
        if (FAILED(m_Fence->SetEventOnCompletion(m_CurrentFenceValue,
                                                 m_fenceEvent))) {
          ThrowErrorMessage("Failed to set fence event");
        }
        // The CPU goes into sleep mode until the alarm goes off (INFINITE means
        // wait indefinitely)
        WaitForSingleObject(m_fenceEvent, INFINITE);
      }
    }

    bool CopyCommandQueueD3D12::GetTimestampFrequency(uint64_t *frequency) {
      return SUCCEEDED(m_pCommandQueue->GetTimestampFrequency(frequency));
    }
}
