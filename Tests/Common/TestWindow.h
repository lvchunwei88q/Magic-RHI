#pragma once

// The tests open their windows through PLFW only. Everything platform-specific lives here: which
// native objects PLFW hands out and how they map onto RHI::NativeWindowHandle. Test bodies stay
// portable, and the platform split mirrors the one the Vulkan backend already makes when it creates
// its surface.

#include <cstdint>
#include <string>

#if defined(_WIN32)
#define PLFW_EXPOSE_NATIVE_WIN32
#elif defined(__linux__)
#define PLFW_EXPOSE_NATIVE_WAYLAND
#endif

#include <plfw3.h>
#include <plfw3native.h>

#include <RHI.hpp>

namespace TestWindow
{
    // Pending window size in pixels, which is what the swap chain resize takes.
    struct SizeState
    {
        uint32_t Width    = 0;
        uint32_t Height   = 0;
        bool     bPending = false;
    };

    inline void OnResize(PLFWwindow* window, int width, int height)
    {
        SizeState* State = static_cast<SizeState*>(plfwGetWindowUserPointer(window));
        if (!State || width <= 0 || height <= 0)
        {
            return;
        }

        // Window size is in screen coordinates, framebuffer size is in pixels; the two differ on
        // scaled displays and the swap chain wants pixels.
        int FramebufferWidth  = 0;
        int FramebufferHeight = 0;
        plfwGetFramebufferSize(window, &FramebufferWidth, &FramebufferHeight);
        if (FramebufferWidth <= 0 || FramebufferHeight <= 0)
        {
            return;
        }

        State->Width    = static_cast<uint32_t>(FramebufferWidth);
        State->Height   = static_cast<uint32_t>(FramebufferHeight);
        State->bPending = true;
    }

    inline PLFWwindow* Create(int Width, int Height, const std::string& Title, SizeState& State)
    {
        if (!plfwInit())
        {
            return nullptr;
        }

        PLFWwindow* window = plfwCreateWindow(Width, Height, Title.c_str(), nullptr, nullptr);
        if (!window)
        {
            plfwTerminate();
            return nullptr;
        }

        plfwSetWindowUserPointer(window, &State);
        plfwSetWindowSizeCallback(window, OnResize);
        plfwShowWindow(window);
        return window;
    }

    // Destroy the swap chain before calling this: it is bound to the window.
    inline void Destroy(PLFWwindow* window)
    {
        if (window)
        {
            plfwDestroyWindow(window);
        }
        plfwTerminate();
    }

    // The native objects the swap chain is created against.
    inline RHI::NativeWindowHandle GetNativeHandle(PLFWwindow* window)
    {
        RHI::NativeWindowHandle Handle = {};
#if defined(_WIN32)
        Handle.Window   = reinterpret_cast<uint64_t>(plfwGetWin32Window(window)); // HWND
        Handle.Instance = reinterpret_cast<uint64_t>(GetModuleHandle(nullptr));   // HINSTANCE
#elif defined(__linux__)
        Handle.Window   = reinterpret_cast<uint64_t>(plfwGetWaylandWindow(window)); // wl_surface*
        Handle.Instance = reinterpret_cast<uint64_t>(plfwGetWaylandDisplay());      // wl_display*
#endif
        return Handle;
    }
}