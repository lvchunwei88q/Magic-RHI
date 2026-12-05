#pragma once

// Platform bridge for the DXC COM-like API.
//
// Windows: dxcapi.h assumes the caller already has <windows.h> included, and
//          historically we additionally pulled in <wrl/client.h> for ComPtr.
// POSIX:   dxcapi.h pulls in WinAdapter.h itself, which supplies HRESULT, GUID,
//          IID, LPCWSTR and IID_PPV_ARGS.
//
// Ownership is expressed with std::unique_ptr + DxcReleaser instead of ComPtr,
// because DXC objects are reference-counted through IUnknown::AddRef/Release
// and have no virtual destructor.

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

#include <include/dxcapi.h>

#include <memory>

namespace RHI {

// Calls Release() instead of delete, which is what COM objects require.
struct DxcReleaser
{
    template <typename T>
    void operator()(T* object) const noexcept
    {
        if (object != nullptr)
        {
            object->Release();
        }
    }
};

template <typename T>
using DxcPtr = std::unique_ptr<T, DxcReleaser>;

// QueryInterface wrapper. DXC out-parameters are void** based, so callers must
// hand out a raw pointer first and adopt it afterwards.
template <typename To, typename From>
bool QueryDxc(From* from, DxcPtr<To>& out)
{
    out.reset();

    if (from == nullptr)
    {
        return false;
    }

    To* raw = nullptr;
    if (FAILED(from->QueryInterface(IID_PPV_ARGS(&raw))))
    {
        return false;
    }

    out.reset(raw);
    return true;
}

} // namespace RHI