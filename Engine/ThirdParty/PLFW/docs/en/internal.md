# Source Tree and Internal Interfaces <a name="internals_guide"></a>

This page is for people who want to **modify the library**: how the source tree is
organized, where internal structures are defined, how to add a backend, and which
build-time macros and coding conventions are used. If you only want to build the
library and link it into your program, see [Building and Linking](build.md#compile_guide).

## Source Tree Layout <a name="internals_layout"></a>

`src/` is divided into four layers: the backend-independent public core, OS primitives,
the backend directories, and the platform table that connects them.

```text
src/
├── internal.h  platform.h            internal structures and platform declarations
├── mappings.h                        built-in joystick mappings (compiled from source)
├── plfw.rc.in                        Windows DLL version-resource template
├── init.c  input.c  monitor.c  window.c   backend-independent public API
├── platform.c                        platform table: backend selection
├── posix/            posix_time.* posix_thread.* posix_module.c posix_poll.*
│                     non-Windows OS primitives (shared by Wayland and Null)
├── null/             null_init.c null_monitor.c null_window.c
│                     null_joystick.c/h  null_platform.h
├── win32/            win32_init.c win32_monitor.c win32_window.c
│                     win32_joystick.c/h  win32_platform.h
│                     win32_time.* win32_thread.* win32_module.c
└── wayland/          wl_init.c wl_monitor.c wl_window.c wl_platform.h
                      linux_joystick.c/h
```

Three rules:

- Files in the root directory must **not include** backend headers.
- Backends must not include one another.
- `platform.h` is the only file that knows about all backends.

To add a backend, create a `src/<backend>/` directory, add state macros and an include
branch to `platform.h`, and add a `target_sources` section to `src/CMakeLists.txt`.
For the `.c` files, macros, and libraries needed for a manual build, see
[Manual Compilation](build.md#compile_manual).

## Public Interface <a name="internals_public"></a>

`include/PLFW/plfw3.h` is the sole public header; `include/PLFW/plfw3native.h` exposes
native handles. All exported symbols are marked with `PLFWAPI` (`__declspec(dllexport)`
or a visibility attribute) and defined in `src/*.c`. The public header depends only on
C standard headers such as `<stddef.h>`, `<stdint.h>`, and `<stdarg.h>`, along with
basic platform types; it does not include any graphics API headers.

## Native Interface <a name="internals_native"></a>

Implementations of `plfw3native.h` are in `src/win32/win32_window.c`
(`plfwGetWin32Window`) and `src/wayland/wl_window.c`
(`plfwGetWaylandDisplay` / `plfwGetWaylandWindow`). Each accessor is only available
when its corresponding backend is compiled, so a missing backend causes a link error
rather than a runtime `NULL`. This is intentional.

## Internal Interface <a name="internals_internal"></a>

`src/internal.h` defines all internal structures:

- `_PLFWwindow`: native handles, input state, callback table, size and scale caches, and
  the user pointer;
- `_PLFWmonitor`, `_PLFWvidmode`, and `_PLFWcursor`;
- `_PLFWjoystick`: axis, button, and hat buffers and mappings;
- `_PLFWlibrary`: global singleton containing the platform table, error state, timer,
  and joystick array;
- `_PLFWallocator` and helper macros such as `_PLFW_REQUIRE_INIT`.

There is **no** `_GLFWcontext` or `_GLFWctxconfig`, and no `window->context`. This is the
largest structural difference from upstream. Code that attaches a context to a window
must not be present.

## Platform Layer <a name="internals_platform"></a>

`src/platform.h` defines the `_PLFW_PLATFORM_*` state macros using `_PLFW_WIN32`,
`_PLFW_WAYLAND`, and (always available) Null, then includes the corresponding backend
headers.

`src/platform.c` contains an array of `_PLFWplatform` structures. Each entry provides
function pointers such as `init`, `terminate`, `createWindow`, `destroyWindow`, and
`pollEvents`. `plfwInit` selects an entry using the `PLFW_PLATFORM` hint and the result
of `plfwPlatformSupported`.

- The platform table contains only Win32, Wayland, and Null.
- The only platform IDs are `PLFW_ANY_PLATFORM`, `PLFW_PLATFORM_WIN32`,
  `PLFW_PLATFORM_WAYLAND`, and `PLFW_PLATFORM_NULL`. X11 and Cocoa constants have been
  removed; their former numeric values are now treated as unknown IDs
  (`plfwInitHint` reports `PLFW_INVALID_ENUM`, and `plfwPlatformSupported` returns
  `PLFW_FALSE`).

## Event Interface <a name="internals_event"></a>

Backends call the `_plfwInput*` functions from their native message loops
(`_plfwInputKey`, `_plfwInputMouseClick`, `_plfwInputCursorPos`,
`_plfwInputWindowSize`, `_plfwInputWindowCloseRequest`, and others). `src/input.c` and
`src/window.c` maintain state and dispatch callbacks consistently. A new backend should
implement the platform-table functions and report events through `_plfwInput*`; do not
call user callbacks directly.

`plfwPollEvents` → platform-table `pollEvents` → backend reads native events → `_plfwInput*`.
On Linux, `plfwWaitEvents` blocks using `poll()` in `posix/posix_poll.c`; on Windows it
uses `MsgWaitForMultipleObjects`. `plfwPostEmptyEvent` wakes the loop through an
internal event/pipe pair.

## Configuration Macros <a name="internals_config"></a>

Macro | Purpose
--- | ---
`_PLFW_WIN32` | Build the Win32 backend
`_PLFW_WAYLAND` | Build the Wayland backend
`_PLFW_BUILD_DLL` | Build the target as a DLL (set by CMake)
`HAVE_MEMFD_CREATE` | Use `memfd_create` for anonymous buffers on Linux (detected automatically)
`_PLFW_USE_HYBRID_HPG` | Force a high-performance GPU on Win32 (corresponds to the `PLFW_USE_HYBRID_HPG` option)
`_CRT_SECURE_NO_WARNINGS` | Suppress CRT deprecation warnings under MSVC
`_DEFAULT_SOURCE` | Enable glibc POSIX extensions on Linux (such as `poll`)

The Null backend has no dedicated macro: it is always compiled and is enabled only when
`PLFW_PLATFORM_NULL` is explicitly requested.

## Tests and Coding Conventions <a name="internals_static"></a>

- `src/mappings.h` contains the repository's built-in SDL_GameControllerDB mappings and
  is compiled directly. A normal build does not download or generate a mapping file.
- `tests/smoke.c` is the repository's only self-check program (controlled by
  `PLFW_BUILD_TESTS`). It is registered with CTest as `smoke`, so `ctest` runs it. It is
  also a regular executable that can be run manually or called by an external test
  driver; exit code 0 means all checks passed. It asserts that X11 and Cocoa backends
  are not part of the build, preventing them from being accidentally reintroduced.
- `-Wall` / `/W3` are enabled by default; this repository requires zero warnings.
