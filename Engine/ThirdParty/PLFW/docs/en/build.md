# Building and Linking <a name="compile_guide"></a>

This guide covers building the library (dependencies, CMake options, outputs, and manual
compilation) and linking it into your own program (headers, macros, and linker settings).
If you want to modify the library and need to understand its source layout and internal
interfaces, see [Source Tree and Internals](internal.md#internals_guide).

## Building with CMake <a name="compile_cmake"></a>

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Windows builds must use MSVC and Linux builds must use GCC. These are hard requirements:
configuration rejects other compilers (MinGW, Clang, clang-cl, and MSYS2) with
`message(FATAL_ERROR)`. On Windows, run from an "x64 Native Tools Command Prompt" (or
call `vcvars64.bat` first) so `cl.exe` and `ninja.exe` are on `PATH`. You can also use a
Visual Studio generator; check `cmake --help` for supported versions, for example
`-G "Visual Studio 17 2022" -A x64`.

Build outputs include:

- `build/src/plfw3.lib` (Windows/MSVC) or `libplfw3.a` (Linux)
- `build/tests/smoke.exe`, `build/examples/window-input.exe`,
  `build/examples/multi-window.exe`, and `build/examples/hello-window.exe` when
  `PLFW_BUILD_TESTS` / `PLFW_BUILD_EXAMPLES` are enabled

Run the self-check:

```sh
ctest --test-dir build              # single-configuration generators: Ninja, Makefiles, etc.
ctest --test-dir build -C Release   # multi-configuration generators such as Visual Studio
```

`tests/smoke.c` is a smoke test that does not require a graphics context. It is
registered with CTest as `smoke`: it initializes the library, creates a window, queries
properties, processes events, and shuts down, while skipping assertions that require
compositor capabilities on Wayland. It is also a regular executable and can be run
directly as `build/tests/smoke.exe` (or `build/tests/smoke` on Linux). Exit code 0 means
all checks passed, so it can also be called by your own test driver.

### Minimal Build of the Library Only <a name="compile_compile"></a>

```sh
cmake -S . -B build -DPLFW_BUILD_TESTS=OFF -DPLFW_BUILD_EXAMPLES=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

During configuration, you should see only `-- Including Wayland support` (or
`-- Including Win32 support` on Windows). There should be no X11-related messages.

## Dependencies <a name="compile_deps"></a> <a name="compat_guide"></a>

### Windows <a name="compat_win32"></a>

Only **MSVC (2015 or later)** and the Windows SDK are required; there are no third-party
dependencies. The Win32 backend uses the following system capabilities, and CMake links
the corresponding import libraries:

Dependency / capability | Purpose | Effect if unavailable
--- | --- | ---
Windows 7 or later | APIs such as `SetProcessDpiAwareness` | Older systems are unsupported
`user32.dll` | Windows, message loop, and input | The library cannot run
`gdi32.dll` | Cursors, display modes, and DIB cursors | Link failure
XInput | Joysticks | Joysticks unavailable
Raw Input | `PLFW_RAW_MOUSE_MOTION` | Falls back to ordinary mouse input
High-DPI APIs | Content scale (`plfwGetWindowContentScale`) | Scale remains `1.0`
Display-mode switching | Fullscreen windows | Falls back to windowed mode

Only the Win32 backend is available on Windows. Setting `PLFW_BUILD_WIN32=OFF` produces
a library with only the Null backend.

### Linux (Wayland) <a name="compat_wayland"></a>

Required build dependencies:

- `wayland-client`, `wayland-cursor` (≥ 0.2.7), and `xkbcommon` (≥ 0.5.0); their
  pkg-config names are the same;
- `wayland-scanner` (a command-line tool from the `wayland` package), used to generate
  client protocol headers from the XML files in `deps/wayland/`;
- `libdecor` is optional. Without it, window decorations fall back to PLFW's simple
  decorations.

Install the dependencies on Ubuntu / Debian:

```sh
sudo apt install build-essential cmake ninja-build \
    libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev
```

At runtime, support also depends on the protocols offered by the compositor. Six are
**required**:

Protocol | Purpose
--- | ---
`wl_compositor` / `wl_surface` | Create surfaces
`wl_seat` | Input-device entry point; **without a seat, clipboard and input are unavailable**
`wl_pointer` / `wl_keyboard` | Mouse / keyboard
`xdg_wm_base` | Top-level windows, maximize, fullscreen, and decoration negotiation
`wl_shm` | Cursor images and shared-memory buffers
`wl_output` | Monitors

The following are optional and degrade gracefully when unavailable:

Protocol / component | Effect when unavailable
--- | ---
`xdg_decoration` | No server-side decorations; use libdecor or PLFW decorations instead
`libdecor` | Decorations fall back to PLFW's simple title bar
`relative_pointer` | `PLFW_CURSOR_DISABLED` falls back to a hidden cursor
`pointer_constraints` | Cursor cannot be confined to a window
`fractional_scale` | Fractional scale falls back to integer scale, reducing `plfwGetWindowContentScale` precision
`viewporter` | Fullscreen scaling path falls back
`idle_inhibit` | Cannot prevent the display from sleeping
`xdg_activation` | `plfwRequestWindowAttention` has no effect
`wl_data_device` | Clipboard and file drops are unavailable (`PLFW_FEATURE_UNAVAILABLE` is reported)

The following capabilities are explicitly unsupported (calls report
`PLFW_FEATURE_UNAVAILABLE` or are ignored): client-side window positioning
(`plfwSetWindowPos`), cursor positioning (`plfwSetCursorPos`), window icons, gamma, and
forcing focus. Monitor positions can only report values supplied by the compositor.
The relevant sections of the window and input guides describe each behavior.

This build does not depend on XWayland and has no X11 backend. Applications running
under XWayland are treated as X11 clients, which this library does not support, so
XWayland is not a fallback. Use `PLFW_PLATFORM_NULL` when no display is available.

### Optional Tools

- Weston or another Wayland compositor is needed for runtime validation; CI can use
  `weston --headless`.

## Generating Wayland Protocol Code <a name="compile_generate"></a>

`src/CMakeLists.txt` invokes `wayland-scanner` for each of the nine XML files in
`deps/wayland/`:

```sh
wayland-scanner client-header <file>.xml <file>-client-protocol.h
wayland-scanner private-code  <file>.xml <file>-client-protocol-code.h
```

Protocol file | Purpose
--- | ---
`wayland.xml` | Core protocol (`wl_seat`, `wl_pointer`, `wl_data_device`, etc.)
`viewporter.xml` | Viewport scaling
`xdg-shell.xml` | Top-level windows, maximize, fullscreen, and decoration negotiation
`idle-inhibit-unstable-v1.xml` | Preventing the display from sleeping
`pointer-constraints-unstable-v1.xml` | Confining the cursor
`relative-pointer-unstable-v1.xml` | Raw mouse movement
`fractional-scale-v1.xml` | Fractional scaling
`xdg-activation-v1.xml` | Requesting attention / activation
`xdg-decoration-unstable-v1.xml` | Client/server decoration negotiation

Generated files go into the build directory and do not modify the source tree. **All
nine XML files must be included when packaging the source**, or configuration fails
because files are missing.

## Build Options <a name="compile_options"></a>

Option | Default | Description
--- | --- | ---
`BUILD_SHARED_LIBS` | `OFF` | Build a shared library; see [Shared Libraries](#compile_options_shared)
`PLFW_BUILD_WIN32` | `ON` on Windows | Build the Win32 backend
`PLFW_BUILD_WAYLAND` | `ON` on Unix | Build the Wayland backend
`PLFW_BUILD_EXAMPLES` | `ON` when this is the top-level source tree | Build the three examples in `examples/`
`PLFW_BUILD_TESTS` | `ON` when this is the top-level source tree | Build `tests/smoke.c`
`PLFW_USE_HYBRID_HPG` | `OFF` | Relevant only to Win32: force a high-performance GPU. This build has no graphics context, so the retained option has little effect.
`USE_MSVC_RUNTIME_LIBRARY_DLL` | `ON` | Use the dynamic CRT under MSVC

X11 / Cocoa options (`PLFW_BUILD_X11`, `PLFW_BUILD_COCOA`, and the older
`GLFW_USE_OSMESA`, `GLFW_USE_WAYLAND`) **do not exist**. If passed, CMake does not
recognize them and marks them as unused by the project.

### Shared Libraries <a name="compile_options_shared"></a>

```sh
cmake -S . -B build-shared -DBUILD_SHARED_LIBS=ON
```

The outputs are `plfw3.dll` + `plfw3dll.lib` on Windows, or `libplfw.so.3.5` on Linux
(SONAME `libplfw.so.3`). The Windows DLL gets a version resource generated
automatically. Applications using the DLL must define `PLFW_DLL`; the CMake `plfw`
target adds it automatically as an `INTERFACE` definition.

### Windows-Only Options <a name="compile_options_win32"></a>

- `USE_MSVC_RUNTIME_LIBRARY_DLL=OFF`: use the static CRT, usually only when you know the
  entire dependency chain is statically linked.
- Hardening options (DEP, ASLR, and high-entropy ASLR) are enabled by the MSVC linker by
  default; this repository provides no switches for them.

### Unix-Only Options <a name="compile_options_unix"></a>

- `PLFW_BUILD_WAYLAND=OFF`: build a library with only the Null backend, for headless
  applications or display-free CI.
- `WAYLAND_SCANNER_EXECUTABLE`: manually specify the path to `wayland-scanner`.

### Cross-Compilation <a name="compile_cross"></a>

Cross-compiling from Linux to Windows is **not supported**. Windows targets must be
built with MSVC, and the repository does not provide a mingw-w64 toolchain file. To
validate a Windows build from Linux, use a Windows machine or Windows CI with MSVC.

## Editor Integration (VS Code / clangd) <a name="compile_editor"></a>

CMake writes `compile_commands.json` only for **single-configuration generators**:
Ninja and Makefiles generate it automatically (`CMakeLists.txt` enables
`CMAKE_EXPORT_COMPILE_COMMANDS` for standalone builds), but the Visual Studio generator
does not. It generates `.sln` / `.vcxproj` files, which do not provide the compile
database expected by editors.

For code completion, create a separate Ninja build directory alongside the `.sln`
build:

```bat
:: Windows, in an "x64 Native Tools Command Prompt" (or call vcvars64.bat first)
cmake -S . -B build-ninja -G Ninja -DCMAKE_BUILD_TYPE=Release
```

Visual Studio's `ninja.exe` is under
`Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\`. Add it to `PATH` if needed, or
choose the generator specified by the VS Code CMake Tools extension.

```sh
# Linux
cmake -S . -B build-ninja -G Ninja -DCMAKE_BUILD_TYPE=Release
```

After configuration, `build-ninja/compile_commands.json` is the complete compilation
database, including `-D_PLFW_WIN32` / `-D_PLFW_WAYLAND`, include paths, and warning
options. Rerun `cmake -S . -B build-ninja` after changing `CMakeLists.txt` or adding /
removing source files to refresh it; rebuilding is not necessary.

Choose either VS Code client below. `.vscode/settings.json` is ignored by `.gitignore`
and is intended for local configuration:

```json
{
    "C_Cpp.default.compileCommands": "${workspaceFolder}/build-ninja/compile_commands.json",
    "clangd.arguments": ["--compile-commands-dir=${workspaceFolder}/build-ninja"]
}
```

`clangd` also needs to know this is a C project using C99; the repository's `.c` files
make the language clear by default. To inspect one platform only, pass an option such
as `-DPLFW_BUILD_WAYLAND=OFF` to the Ninja directory; the database updates accordingly.

## Manual Compilation <a name="compile_manual"></a>

Without CMake, select files according to the source-tree layers. See
[Source Tree Layout](internal.md#internals_layout) for the directory responsibilities;
the groups below can be used directly.

**Common core** (required by either backend):

```text
src/init.c  src/input.c  src/monitor.c  src/platform.c  src/window.c
src/null/null_init.c  src/null/null_monitor.c
src/null/null_window.c  src/null/null_joystick.c
src/internal.h  src/platform.h  src/mappings.h   (headers)
```

Add one OS layer (`src/posix/` and `src/win32/` contain OS primitives, not backends):

```text
Windows: src/win32/win32_time.c src/win32/win32_thread.c src/win32/win32_module.c
Linux:   src/posix/posix_time.c src/posix/posix_thread.c src/posix/posix_module.c
```

Win32 backend (macros `_PLFW_WIN32`, `UNICODE`, `_UNICODE`, and
`_CRT_SECURE_NO_WARNINGS`):

```text
src/win32/win32_init.c src/win32/win32_joystick.c
src/win32/win32_monitor.c src/win32/win32_window.c
```

Link with `-lgdi32` (the other system libraries are linked by default).

Wayland backend (macros `_PLFW_WAYLAND` and `_DEFAULT_SOURCE`; on Linux,
`linux_joystick.c` also has `_PLFW_LINUX` semantics):

```text
src/wayland/wl_init.c src/wayland/wl_monitor.c src/wayland/wl_window.c
src/wayland/linux_joystick.c src/posix/posix_poll.c
deps/wayland/*.xml  -> 18 headers/source files generated by wayland-scanner
```

Link the final executable with `-ldl -lm`. The library loads
`libwayland-client.so.0`, `libwayland-cursor.so.0`, and `libxkbcommon.so.0` at runtime
using `dlopen`, so compilation and linking do not require these libraries, but the
runtime environment must have them installed. Define `HAVE_MEMFD_CREATE` according to
availability; the build still works without it, but loses one optimization path.

Example manual build (Linux):

```sh
gcc -c -std=c99 -D_DEFAULT_SOURCE -D_PLFW_WAYLAND -Iinclude -Isrc \
    src/*.c src/null/*.c src/posix/*.c src/wayland/*.c build/wl-proto/*.c
gcc my_program.o libplfw_objects.a -ldl -lm -o my_program
```

**Important:** manual builds must include `src/platform.c`, which implements backend
selection (the platform table). Omitting it causes a link error for `plfwInit`.

## Using the Library in Your Program <a name="build_guide"></a>

This section explains which headers and macros to use and what to pass to the linker.

### Including Headers <a name="build_include"></a>

```c
#include <PLFW/plfw3.h>
```

The public header contains only declarations, constants, and opaque handles. It does
**not** include GL / EGL / Vulkan / OSMesa headers or define switches that control
whether GL headers are included (those macros do not exist in this build). It can
therefore coexist with D3D, Vulkan, or GDI headers in any include order.

For native window handles:

```c
#define PLFW_EXPOSE_NATIVE_WIN32      // Windows: HWND, HINSTANCE
#include <PLFW/plfw3native.h>

#define PLFW_EXPOSE_NATIVE_WAYLAND    // Linux: wl_display*, wl_surface*
#include <PLFW/plfw3native.h>
```

`plfw3native.h` exposes only these two backend sections and six accessors total: Win32
provides `plfwGetWin32Adapter` (adapter device name), `plfwGetWin32Monitor` (monitor
device name), and `plfwGetWin32Window` (`HWND`); Wayland provides `plfwGetWaylandDisplay`,
`plfwGetWaylandMonitor` (`wl_output*`), and `plfwGetWaylandWindow` (`wl_surface*`).
Symbols for a backend that was not compiled are not available.

### Compilation Macros <a name="build_macros"></a>

Macro | Purpose
--- | ---
`PLFW_DLL` | Define when linking against the PLFW DLL (the CMake `plfw` target propagates it automatically)
`PLFW_EXPOSE_NATIVE_WIN32` | Expose Win32 handle accessors from `plfw3native.h`
`PLFW_EXPOSE_NATIVE_WAYLAND` | Expose Wayland handle accessors from `plfw3native.h`

The library uses `_PLFW_WIN32` / `_PLFW_WAYLAND` to select backends. The build system
defines them; do not define them manually in applications.

### Linking <a name="build_link"></a>

The default build creates a static library. On Windows, additionally link `gdi32`:

- Windows: `plfw3.lib` (MSVC, the only supported toolchain)
- Linux: `libplfw3.a`, plus `dl` and `m`. Wayland client, cursor-theme, and xkbcommon
  libraries are loaded at runtime with `dlopen`, so they need not be linked, but the
  corresponding runtime packages must be installed.

When building the library from source with CMake, the `plfw` target handles platform
dependencies. When linking manually, add the platform-specific dependencies described
above.

#### Windows (Visual Studio) <a name="build_link_win32"></a>

Add `plfw3.lib` to Additional Dependencies, then add the system library:

```text
plfw3.lib
gdi32.lib
```

Debug and release CRT settings must match. When building with CMake,
`USE_MSVC_RUNTIME_LIBRARY_DLL=ON` (the default) uses the dynamic CRT. For the DLL build,
link `plfw3dll.lib` and define `PLFW_DLL` in your code.

#### Building from Source with CMake <a name="build_link_cmake_source"></a>

```cmake
set(PLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/plfw)

target_link_libraries(my_app PRIVATE plfw)
```

`add_subdirectory` adds the `plfw` target to the same build and propagates include
directories and dependencies automatically. `PLFW_BUILD_TESTS` /
`PLFW_BUILD_EXAMPLES` default to `ON` only when PLFW is the top-level project; they are
already off when included as a subdirectory, but you can set them explicitly to `OFF`
if preferred.
