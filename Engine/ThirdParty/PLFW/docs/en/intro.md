# PLFW Overview <a name="intro_guide"></a> <a name="mainpage"></a>

PLFW (**Platform Library FrameWork**) is a free, open-source, cross-platform
**window, input, and event** library. This repository is a modified fork of GLFW 3.5.1:
all graphics initialization code (OpenGL, OpenGL ES, EGL, WGL, GLX, NSGL, OSMesa, and
Vulkan) has been removed. The library only creates windows, receives input, and
dispatches events.

The backends are limited to Windows **Win32** and Linux **Wayland**, plus **Null**
(headless, for automated testing without a window system). The X11 and Cocoa backends
have been removed entirely. The only platform IDs are `PLFW_ANY_PLATFORM`,
`PLFW_PLATFORM_WIN32`, `PLFW_PLATFORM_WAYLAND`, and `PLFW_PLATFORM_NULL`.

This page covers four topics: what the library is and where to find each guide; how to
initialize and terminate it; how errors are reported; and the library's design and
compatibility conventions. Since the library no longer creates graphics contexts,
**the application decides what to draw in a window**: D3D11/D3D12, Vulkan, GDI,
Direct2D, or nothing at all.

## Guide Index <a name="index"></a>

- **This page** – library purpose, initialization, error handling, coordinates, and conventions
- [Windows and Monitors](window.md#window_guide) – creating windows, hints, attributes,
  events, monitor enumeration, video modes, content scale, gamma, and fullscreen
- [Input Guide](input.md#input_guide) – keyboard, mouse, joysticks, gamepads, timers,
  clipboard, and file drops
- [Building and Linking](build.md#compile_guide) – dependencies and protocol matrix,
  CMake options, manual compilation, and linking the library into a program
- [Source Tree and Internals](internal.md#internals_guide) – source layout, internal
  structures, platform table, event interface, configuration macros, and coding
  conventions (for library developers)

For runnable examples, `examples/hello-window.c` is a minimal template (creates a
640×400 window and exits on Escape or a close request), `examples/window-input.c`
prints input events, and `examples/multi-window.c` drives three windows from one event
loop.

[`plfw3.h`](../../include/PLFW/plfw3.h) documents each function in detail. The Markdown
guides in `docs/` can be read with any editor or Markdown renderer; the repository does
not generate HTML during the build.

## Initialization and Termination <a name="intro_init"></a>

### Initialization <a name="intro_init_init"></a>

```c
int plfwInit(void);
```

Returns `PLFW_TRUE` on success. On failure it returns `PLFW_FALSE` and sets an error
code. Call it once per process, from the main thread. Window, input, event, monitor, and
joystick APIs are available after successful initialization.

Only a few functions may be called before initialization:
`plfwSetErrorCallback`, `plfwGetError`, `plfwInitHint`, and `plfwInitAllocator`. Use
them to install an error callback, select a backend, or specify an allocator.

### Initialization Hints <a name="init_hints"></a>

Call `plfwInitHint` **before** `plfwInit`; changing hints after initialization has no
effect.

Hint | Default | Description
---- | ------- | -----------
`PLFW_JOYSTICK_HAT_BUTTONS` | `PLFW_TRUE` | Also report joystick hats as `PLFW_GAMEPAD_BUTTON_DPAD_*` buttons
`PLFW_PLATFORM` | `PLFW_ANY_PLATFORM` | Select a backend; see [Runtime Backend Selection](#platform)
`PLFW_WAYLAND_LIBDECOR` | `PLFW_WAYLAND_PREFER_LIBDECOR` | Whether to use libdecor for Wayland client-side decorations; `PLFW_WAYLAND_DISABLE_LIBDECOR` always uses PLFW's simple decorations

### libdecor Hint <a name="PLFW_WAYLAND_LIBDECOR_hint"></a>

Wayland decorations can come from the compositor (`xdg-decoration`) or be drawn
client-side (by libdecor or PLFW). `PLFW_WAYLAND_LIBDECOR` controls the client-side
choice:

- `PLFW_WAYLAND_PREFER_LIBDECOR` (default): use libdecor when available, otherwise
  fall back to PLFW's simple decorations.
- `PLFW_WAYLAND_DISABLE_LIBDECOR`: always use PLFW's decorations, useful if you want
  full control over title-bar drawing or do not want to link libdecor.

This hint has no effect when the compositor provides `xdg-decoration` and the client
chooses server-side decorations.

### Runtime Backend Selection <a name="platform"></a>

Only three backends are available in this build:

- `PLFW_PLATFORM_WIN32` – Windows; always compiled in.
- `PLFW_PLATFORM_WAYLAND` – Linux; compiled when `PLFW_BUILD_WAYLAND` is enabled.
- `PLFW_PLATFORM_NULL` – a headless backend with no display-service dependency, for CI
  and unit tests.

Selection rules:

- With `PLFW_ANY_PLATFORM` (the default), a single real backend is tried directly; if
  there are multiple backends, they are tried in table order.
- If a backend such as `PLFW_PLATFORM_WAYLAND` is explicitly selected but is not
  compiled in or the environment cannot use it, initialization reports
  `PLFW_PLATFORM_UNAVAILABLE`.
- `PLFW_PLATFORM_NULL` is enabled only when explicitly selected.

Use `plfwPlatformSupported` to check whether a platform identifier is available. This
build recognizes only Win32, Wayland, and Null. X11/Cocoa constants were removed along
with their backends, and their former numeric values are treated as unknown and return
`PLFW_FALSE`. `plfwGetPlatform` returns the backend actually selected.

Since Linux now has only Wayland, there is **no fallback to `DISPLAY`**. If `DISPLAY`
points to an unavailable X server, it has no effect; `plfwInit` fails while connecting
to Wayland. To run without a display, explicitly use `PLFW_PLATFORM_NULL`.

### Custom Allocator <a name="init_allocator"></a>

```c
plfwInitAllocator(&allocator);
```

`PLFWallocator` contains three function pointers (`allocate`, `reallocate`, and
`deallocate`) and a `user` pointer. The allocator must handle every allocation made by
the library. This lets embedded or memory-pool-based applications manage PLFW's heap
usage. Set it before initialization; pass `NULL` to restore the default allocator.

### Termination <a name="intro_init_terminate"></a>

```c
void plfwTerminate(void);
```

Destroys any remaining windows, monitor objects, cursors, and joystick state, and
unloads backend resources. Call `plfwInit` again before using PLFW afterward. The error
callback and custom allocator are not cleared.

## Error Handling <a name="error_handling"></a>

PLFW reports failures using an error code and description. There are two equivalent
ways to retrieve them:

- Callback: register `void (*)(int code, const char* description)` with
  `plfwSetErrorCallback`. Errors are reported asynchronously and may occur inside any
  API call.
- Polling: call `plfwGetError` to get the most recent error code and description. It
  returns `PLFW_NO_ERROR` when there is no error.

Errors are not printed automatically. Install a callback to see them:

```c
static void errorCallback(int code, const char* description)
{
    fprintf(stderr, "PLFW error 0x%08X: %s\n", (unsigned int) code, description);
}

plfwSetErrorCallback(errorCallback);
```

Error-code categories include `PLFW_NOT_INITIALIZED`, `PLFW_INVALID_ENUM`,
`PLFW_INVALID_VALUE`, `PLFW_OUT_OF_MEMORY`, `PLFW_PLATFORM_ERROR`,
`PLFW_PLATFORM_UNAVAILABLE`, `PLFW_FEATURE_UNAVAILABLE`, `PLFW_CURSOR_UNAVAILABLE`,
and `PLFW_FORMAT_UNAVAILABLE`. Three additional codes are reserved for compatibility
and are never produced by this build: `PLFW_NO_CURRENT_CONTEXT`,
`PLFW_API_UNAVAILABLE`, and `PLFW_VERSION_UNAVAILABLE`. See the README migration notes.

When a backend lacks a capability, PLFW reports `PLFW_FEATURE_UNAVAILABLE` rather than
silently ignoring the request. Examples:

- Wayland does not allow clients to position windows:
  `plfwSetWindowPos` reports this error, while position queries return the platform's
  default value.
- If a Wayland compositor has no seat or `wl_data_device_manager`, clipboard
  operations report this error; see [Clipboard](input.md#clipboard).
- If the current cursor theme does not contain a requested cursor shape, the error is
  `PLFW_CURSOR_UNAVAILABLE`.

Do **not** call PLFW from inside an error callback; doing so can cause reentrancy. Only
record or forward the error there.

## Minimal Runnable Program <a name="minimal_program"></a>

A window, an event loop, and an exit path are the basic structure:

```c
#include <PLFW/plfw3.h>

plfwSetErrorCallback(errorCallback);   /* see the previous section */

if (!plfwInit())
    return 1;

PLFWwindow* window = plfwCreateWindow(640, 400, "PLFW window", NULL, NULL);
if (!window)
{
    plfwTerminate();
    return 1;
}

plfwSetKeyCallback(window, keyCallback);   /* Escape -> plfwSetWindowShouldClose */

while (!plfwWindowShouldClose(window))
    plfwWaitEventsTimeout(0.1);            /* wait for events instead of busy-looping */

plfwDestroyWindow(window);
plfwTerminate();
```

Notes:

- `plfwCreateWindow(width, height, title, monitor, share)`: width and height must be
  positive; pass `NULL` for `monitor` to create a windowed window. `share` is **ignored**
  in this build, so pass `NULL`.
- By default, windows are visible, resizable, decorated, and focused. Change these
  defaults before creation with [window hints](window.md#window_hints).
- The close flag is set by the close button, Alt+F4, or a compositor close request. You
  can also set it with `plfwSetWindowShouldClose(window, PLFW_TRUE)`.
- See [Event Order](#event_order) for event dispatch order and
  [Keyboard Input](input.md#input_keyboard) for keyboard details.

For a complete compilable example with a size callback and backend-name output, see
`examples/hello-window.c`. `examples/window-input.c` prints a wider range of input events.

## Coordinate Systems <a name="coordinate_systems"></a>

PLFW uses two coordinate systems, and mixing them up is a common source of bugs:

- **Screen coordinates**: window position and size, cursor position, monitor position,
  and video-mode dimensions. These are logical pixels and are independent of system
  scaling (per-monitor DPI).
- **Pixel coordinates**: the framebuffer dimensions returned by
  `plfwGetFramebufferSize`, measured in physical pixels. With
  `PLFW_SCALE_FRAMEBUFFER == PLFW_TRUE` (the default) and 150% system scaling, an
  800×480 window has a 1200×720 framebuffer.

The window content area's upper-left corner is `(0, 0)`, X increases to the right, and Y
increases downward. Monitor positions use the upper-left corner of the primary monitor
as the origin (Wayland does not provide monitor positions). Window positions and
monitor rectangles refer to their upper-left corner, while cursor positions refer to
pixel centers, so they differ by half a pixel.

## Guarantees and Limitations <a name="guarantees_limitations"></a>

### Pointer Lifetimes <a name="lifetime"></a>

Pointers returned by functions with `const char*`, `const unsigned char*`, or
`const float*` results (monitor and joystick names, joystick axes and buttons, video
mode arrays, gamepad names, and so on) are owned by PLFW. They remain valid until the
next call to the related function or destruction of the associated object. Do not free
them or retain them indefinitely.

Strings passed to functions such as `plfwWindowHintString` and `plfwSetWindowTitle` are
copied immediately.

### Reentrancy <a name="reentrancy"></a>

**Do not call PLFW from callbacks, except error callbacks.** During event dispatch the
library may be in an intermediate state. Destroying a window from a key callback,
calling `plfwPollEvents` from a size callback, or enumerating monitors from a monitor
callback can corrupt internal state. Queue such operations and perform them after the
callback returns.

### Thread Safety <a name="thread_safety"></a>

- Initialization, termination, window creation and destruction, event processing,
  input queries, and clipboard operations must run on the **main thread**.
- `plfwGetTime`, `plfwGetTimerValue`, `plfwGetTimerFrequency`, and
  `plfwPostEmptyEvent` may be called from any thread.
- This build has no global "current context" slot, so there is no restriction requiring
  a context to be used on the thread that created it; the library has no contexts.

### Version Compatibility <a name="compatibility"></a>

The 3.x series is source-compatible, but this build intentionally removes context and
X11/Cocoa-related APIs. It is **not** an ABI replacement for upstream GLFW: structure
layouts and the set of functions differ. Recompile code for this library and do not
reference symbols that have been removed.

### Event Order <a name="event_order"></a>

Events are dispatched in the order received from the backend. Within a frame, the
following broad ordering generally applies:

1. Cursor enter/leave, then cursor position, mouse buttons, and scrolling.
2. `PLFW_PRESS` for a key always precedes `PLFW_REPEAT` for that key; `PLFW_RELEASE`
   comes last.
3. Character events (`plfwSetCharCallback`) follow the key event that produced them.
4. Window-size, framebuffer-size, and content-scale callbacks are grouped, but their
   order is not guaranteed.
5. A close request sets the close flag before invoking the close callback.

Do not assume, for example, that all keyboard events precede mouse events in a frame or
that a size callback always precedes a framebuffer callback.

## Version and Build Identification <a name="intro_version"></a>

This build **does not provide a version-query API**: `plfwGetVersion`,
`plfwGetVersionString`, and all three version macros were removed during the rename.
Callers do not need to branch on a version number; use `plfwPlatformSupported` and
`plfwGetPlatform` to detect capability differences.

The version exists only at the repository/build-system level:
`project(PLFW VERSION 3.5.1)` in `CMakeLists.txt` marks the library version. The binary
does not contain version information. When diagnosing an issue, record the platform
backend, build options, and commit hash.
