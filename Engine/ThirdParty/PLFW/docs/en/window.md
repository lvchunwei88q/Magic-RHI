# Windows and Monitors <a name="window_guide"></a>

Windows are the reason this library exists: create one, configure it, receive events,
and eventually destroy it. Since the library no longer creates graphics contexts,
**what you draw in a window is entirely up to you**—D3D11/D3D12, Vulkan, GDI,
Direct2D, or use the window only as a source of events.

The second half of this guide covers monitors. The library manages monitors; you cannot
create them. Use them to query video modes, place fullscreen windows, and read work
areas and gamma.

## Window Objects <a name="window_object"></a>

`PLFWwindow*` is an opaque handle. It may represent a Win32 window, or an `xdg_toplevel`
and a `wl_surface` on Wayland. Internally it also holds input state, callbacks, scale
factors, and other data. Multiple windows are independent.

## Creating a Window <a name="window_creation"></a>

```c
PLFWwindow* window = plfwCreateWindow(800, 480, "Title", NULL, NULL);
if (!window)
    return 1;   // remember to call plfwTerminate()
```

The arguments are content-area width, height, title, monitor, and `share`, in that
order. Width and height must be greater than 0; otherwise the call reports
`PLFW_INVALID_VALUE` and returns `NULL`. `share` is **ignored in this build** and is
present only so upstream code continues to compile; pass `NULL`.

Creation is all-or-nothing: a failure does not leave a partially created window.

## Window Hints <a name="window_hints"></a>

Set hints **before** creating a window. `plfwWindowHint` and
`plfwWindowHintString` write to internal state that applies to the next
`plfwCreateWindow` call and remains in effect until changed or reset with
`plfwDefaultWindowHints`.

### Window Hints <a name="window_hints_wnd"></a>

Hint | Default | Description
--- | --- | ---
`PLFW_RESIZABLE` | `PLFW_TRUE` | Whether the user can resize the window
`PLFW_VISIBLE` | `PLFW_TRUE` | Whether the window is initially visible; with `PLFW_FALSE`, call `plfwShowWindow` after creation
`PLFW_DECORATED` | `PLFW_TRUE` | Whether the window has a title bar, border, and close button; `PLFW_FALSE` creates a borderless window
`PLFW_FOCUSED` | `PLFW_TRUE` | Whether the window receives input focus on creation
`PLFW_AUTO_ICONIFY` | `PLFW_TRUE` | Whether a fullscreen window automatically reverts to windowed mode when it loses focus
`PLFW_FLOATING` | `PLFW_FALSE` | Whether the window stays above other windows
`PLFW_MAXIMIZED` | `PLFW_FALSE` | Whether the window is created maximized
`PLFW_CENTER_CURSOR` | `PLFW_TRUE` | Whether the cursor is centered when a fullscreen window is created
`PLFW_FOCUS_ON_SHOW` | `PLFW_TRUE` | Whether `plfwShowWindow` gives the window focus
`PLFW_MOUSE_PASSTHROUGH` | `PLFW_FALSE` | Whether mouse events pass through the window to windows below it
`PLFW_SCALE_TO_MONITOR` | `PLFW_FALSE` | Whether window size is automatically adjusted for monitor content scale
`PLFW_SCALE_FRAMEBUFFER` | `PLFW_TRUE` | Whether the framebuffer is scaled with content scale (high DPI)
`PLFW_POSITION_X` | `PLFW_ANY_POSITION` | Initial X position; `PLFW_ANY_POSITION` lets the window system choose
`PLFW_POSITION_Y` | `PLFW_ANY_POSITION` | Initial Y position
`PLFW_REFRESH_RATE` | `PLFW_DONT_CARE` | Desired refresh rate for a fullscreen window; `PLFW_DONT_CARE` means no preference

Platform-specific hints:

Hint | Default | Description
--- | --- | ---
`PLFW_WIN32_KEYBOARD_MENU` | `PLFW_FALSE` | Whether a standalone `Alt` press is sent to the window menu (Win32)
`PLFW_WIN32_SHOWDEFAULT` | `PLFW_FALSE` | Whether the system uses the position and size from `STARTUPINFO` (Win32)

String hint (`plfwWindowHintString`):

Hint | Default | Description
--- | --- | ---
`PLFW_WAYLAND_APP_ID` | `NULL` | `app_id` sent to the compositor, used for taskbar grouping and desktop-file matching; defaults to the executable name

Upstream X11, Cocoa, and graphics-API-related hints (`GLFW_X11_*`, `GLFW_COCOA_*`,
color bit depths, context hints, and window attributes other than `GLFW_VISIBLE`) do not
exist in this build. Passing one reports `PLFW_INVALID_ENUM`.

### Hint Value Semantics <a name="window_hints_values"></a>

- Boolean hints take `PLFW_TRUE` or `PLFW_FALSE`, which are 1 and 0 in this build.
- `PLFW_POSITION_X/Y` take integer screen coordinates;
  `PLFW_ANY_POSITION` (`0x80000000`) means any position.
- `PLFW_REFRESH_RATE` takes an integer in Hz; `PLFW_DONT_CARE` (`-1`) means any rate.
- Most out-of-range values are clamped to a valid range rather than reported as errors.
  For example, the backend substitutes the closest available mode for an excessively
  high refresh rate.

### Hard Constraints <a name="window_hints_hard"></a>

Hints that affect pixel scaling, such as `PLFW_SCALE_FRAMEBUFFER` and
`PLFW_SCALE_TO_MONITOR`, are hard constraints. If the platform cannot satisfy one,
window creation fails with `PLFW_PLATFORM_ERROR` rather than silently changing the
value. Other window hints are best-effort. Query the actual values with
`plfwGetWindowAttrib`, `plfwGetWindowSize`, and `plfwGetFramebufferSize`.

## Destroying a Window <a name="window_destruction"></a>

```c
plfwDestroyWindow(window);
```

The handle becomes invalid immediately, and no further events are generated for it. Do
not destroy a window twice or destroy it from one of its own callbacks. You do not need
to destroy windows individually before exiting; `plfwTerminate` cleans up any that
remain.

## Window Events <a name="window_events"></a>

Each window has its own set of callbacks:

Callback | Trigger
--- | ---
`plfwSetWindowPosCallback` | Window position changes
`plfwSetWindowSizeCallback` | Content-area size changes
`plfwSetWindowCloseCallback` | The user requests closing (the close flag has been set)
`plfwSetWindowRefreshCallback` | Content needs redrawing (window exposed or restored from minimized state)
`plfwSetWindowFocusCallback` | Input focus gained or lost
`plfwSetWindowIconifyCallback` | Minimized or restored
`plfwSetWindowMaximizeCallback` | Maximized or restored
`plfwSetFramebufferSizeCallback` | Framebuffer pixel dimensions change (including DPI changes)
`plfwSetWindowContentScaleCallback` | Content scale changes
`plfwSetKeyCallback`, `plfwSetCharCallback`, `plfwSetCharModsCallback` | Keyboard and text input; see [Input Guide](input.md#input_guide)
`plfwSetMouseButtonCallback`, `plfwSetCursorPosCallback`, `plfwSetCursorEnterCallback`, `plfwSetScrollCallback` | Mouse; see [Input Guide](input.md#input_guide)
`plfwSetDropCallback` | File drop; see [File Drops](input.md#path_drop)

Do not call PLFW or destroy a window from a callback.

## Window Properties <a name="window_properties"></a>

### User Pointer <a name="window_userptr"></a>

```c
plfwSetWindowUserPointer(window, state);
State* state = plfwGetWindowUserPointer(window);
```

Store your own structure (renderer, input buffer, etc.) and retrieve it at the start of
a callback.

### Close Flag <a name="window_close"></a>

```c
if (plfwWindowShouldClose(window)) break;
plfwSetWindowShouldClose(window, PLFW_TRUE);
```

The flag is only a flag; the window is not destroyed automatically. Your main loop
should check it and exit as needed. The backend sets it when the user clicks the close
button or uses a system close shortcut, then calls the close callback. Set it back to
`PLFW_FALSE` inside the callback to cancel closing (for example, to show a confirmation
dialog).

### Window Size <a name="window_size"></a>

```c
int width, height;
plfwGetWindowSize(window, &width, &height);
plfwSetWindowSize(window, 1024, 768);
```

Dimensions are screen coordinates (logical pixels), excluding borders. If either value
is zero or negative, `plfwSetWindowSize` reports `PLFW_INVALID_VALUE`. A window-size
change triggers the size callback.

### Framebuffer Size <a name="window_fbsize"></a>

```c
int width, height;
plfwGetFramebufferSize(window, &width, &height);
```

These are physical pixel dimensions, equal to window size × content scale when
`PLFW_SCALE_FRAMEBUFFER` is `PLFW_TRUE`. Use them as the resolution for a D3D/Vulkan/GDI
surface. A change triggers the framebuffer-size callback; **do not** assume the
framebuffer changed whenever the window-size callback runs.

#### Framebuffer Attributes <a name="window_attribs_fb"></a>

This build has no framebuffer-format hints. Color depth, `GLFW_SRGB_CAPABLE`,
`GLFW_DOUBLEBUFFER`, and similar attributes have been removed, and
`plfwGetWindowAttrib` **does not accept framebuffer attributes**. The only framebuffer
information available is its pixel size and the content scale; choose bit depth and
pixel format through the graphics API when creating your own surface.

### Content Scale <a name="window_scale"></a>

```c
float xscale, yscale;
plfwGetWindowContentScale(window, &xscale, &yscale);
```

This is the scale of the monitor currently containing the window, useful for choosing
physical UI dimensions (for example, lay out a 16-logical-pixel font at 24 pixels when
the scale is 1.5). It may change at runtime; update your UI in the content-scale
callback.

### Size Limits <a name="window_sizelimits"></a>

```c
plfwSetWindowSizeLimits(window, 320, 240, PLFW_DONT_CARE, PLFW_DONT_CARE);
plfwSetWindowAspectRatio(window, 4, 3);              // fixed 4:3
plfwSetWindowAspectRatio(window, PLFW_DONT_CARE, PLFW_DONT_CARE);  // unset
```

Use `PLFW_DONT_CARE` for an unlimited minimum or maximum. Use
`PLFW_DONT_CARE, PLFW_DONT_CARE` to unset the aspect ratio. Both limits and aspect
ratio can be changed at runtime.

### Window Position <a name="window_pos"></a>

```c
int x, y;
plfwGetWindowPos(window, &x, &y);
plfwSetWindowPos(window, 100, 100);
```

Coordinates refer to the upper-left corner of the content area in the virtual desktop.
Wayland does not allow clients to position windows: queries return the position supplied
by the compositor (often `0,0`), and setting a position reports
`PLFW_FEATURE_UNAVAILABLE`. Make features such as "remember window position" conditional
on backend support.

### Window Title <a name="window_title"></a>

```c
plfwSetWindowTitle(window, "New title");
const char* title = plfwGetWindowTitle(window);
```

On Wayland, the title is the `xdg_toplevel` title. `PLFW_WAYLAND_APP_ID` sets the
separate `app_id`.

### Window Icon <a name="window_icon"></a>

```c
PLFWimage images[1];
images[0].width = 32; images[0].height = 32; images[0].pixels = pixels;
plfwSetWindowIcon(window, 1, images);
```

`PLFWimage` uses RGBA8 pixels in row-major order, starting at the upper-left. Wayland's
`xdg_toplevel` has no window-icon concept: the call is accepted but has no effect.
Taskbar icons are determined by the `.desktop` file and `app_id`.

### Minimize and Restore <a name="window_iconify"></a>

```c
plfwIconifyWindow(window);
plfwRestoreWindow(window);
```

Query the state with `plfwGetWindowAttrib(window, PLFW_ICONIFIED)`. A Wayland compositor
may not implement minimizing, in which case the request is ignored.

### Maximize and Restore <a name="window_maximize"></a>

```c
plfwMaximizeWindow(window);
plfwRestoreWindow(window);
```

Query the state with `PLFW_MAXIMIZED`. Maximized and minimized states are mutually
exclusive; `plfwRestoreWindow` from the maximized state restores the previous size.

### Show and Hide <a name="window_hide"></a>

```c
plfwShowWindow(window);
plfwHideWindow(window);
```

If the window was created with `PLFW_VISIBLE` set to `PLFW_FALSE`, show it only after
the first frame is ready to avoid a white flash. On Wayland, the surface exists from
creation; hiding only detaches its content.

### Input Focus <a name="window_focus"></a>

```c
plfwFocusWindow(window);
```

Focus is a request, not a command: the window manager may reject it (Wayland explicitly
does not allow clients to steal focus). It is often ineffective when called from a
background process. Query focus with `PLFW_FOCUSED`.

### Request Attention <a name="window_attention"></a>

```c
plfwRequestWindowAttention(window);
```

This asks the system to draw attention to the window (for example, flash its title bar
or highlight it in the taskbar) without changing focus. On Wayland it uses an
`xdg_activation` request; whether it works depends on the compositor.

### Redrawing <a name="window_refresh"></a>

`plfwSetWindowRefreshCallback` is called when window content needs to be redrawn. It is
needed mainly by event-driven applications that use `plfwWaitEvents`; continuously
rendering applications can ignore it.

### Opacity <a name="window_transparency"></a>

```c
float opacity = plfwGetWindowOpacity(window);
plfwSetWindowOpacity(window, 0.85f);
```

Whole-window opacity: `0` is fully transparent and `1` is opaque. A Wayland compositor
may not implement it.

### Reading and Setting Attributes <a name="window_attribs"></a>

```c
int focused = plfwGetWindowAttrib(window, PLFW_FOCUSED);
plfwSetWindowAttrib(window, PLFW_RESIZABLE, PLFW_FALSE);
```

Attributes accepted by `plfwGetWindowAttrib`:

Attribute | Meaning | Writable
--- | --- | ---
`PLFW_FOCUSED` | Whether the window has input focus | No
`PLFW_ICONIFIED` | Whether the window is minimized | No
`PLFW_VISIBLE` | Whether the window is visible | No
`PLFW_MAXIMIZED` | Whether the window is maximized | No
`PLFW_HOVERED` | Whether the pointer is over the content area | No
`PLFW_RESIZABLE` | Whether the user can resize the window | Yes
`PLFW_DECORATED` | Whether the window has decorations | Yes
`PLFW_FLOATING` | Whether the window stays above others | Yes
`PLFW_AUTO_ICONIFY` | Whether fullscreen loses focus and reverts automatically | Yes
`PLFW_FOCUS_ON_SHOW` | Whether showing the window gives it focus | Yes
`PLFW_MOUSE_PASSTHROUGH` | Whether mouse input passes through the window | Yes

Only attributes marked writable may be passed to `plfwSetWindowAttrib`. Other
attributes report `PLFW_INVALID_ENUM`; invalid values report `PLFW_INVALID_VALUE`.
Requests such as making a window resizable must be expressed as hints before creation.

## Monitors <a name="monitor_guide"></a>

Monitor objects are managed by PLFW; applications cannot create or destroy them. Use
them to query video modes, place fullscreen windows, and read work areas and gamma.

### Monitor Objects and Enumeration <a name="monitor_object"></a> <a name="monitor_monitors"></a>

`PLFWmonitor*` is an opaque handle. When monitors are hot-plugged, PLFW destroys
handles that are no longer valid and creates handles for new monitors, so **do not
cache monitor pointers outside callbacks for long periods**.

```c
int count;
PLFWmonitor** monitors = plfwGetMonitors(&count);
PLFWmonitor* primary = plfwGetPrimaryMonitor();
```

The library owns the returned array; it remains valid until the next call. The system
chooses the primary monitor, which may not be the one you expect. Each monitor has a
name (`plfwGetMonitorName`) that can help identify it. On Wayland, the first monitor in
enumeration order is treated as primary; do not rely on this.

### Monitor Configuration Changes <a name="monitor_event"></a>

```c
void monitorCallback(PLFWmonitor* monitor, int event);

plfwSetMonitorCallback(monitorCallback);
```

`event` is `PLFW_CONNECTED` or `PLFW_DISCONNECTED`. The manager's state may still be
updating when the callback runs; only record the event there and do not enumerate
monitors.

### Monitor Properties <a name="monitor_properties"></a>

#### Video Modes <a name="monitor_modes"></a>

```c
int count;
const PLFWvidmode* modes = plfwGetVideoModes(monitor, &count);
const PLFWvidmode* current = plfwGetVideoMode(monitor);
```

`PLFWvidmode` fields are `width`, `height`, `redBits`, `greenBits`, `blueBits`, and
`refreshRate` (Hz). `plfwGetVideoMode` returns the current mode;
`plfwGetVideoModes` returns all modes supported by the monitor, sorted by resolution
and refresh rate.

This build has no framebuffer bit-depth hints, so `*Bits` values are nominal platform
reports and cannot be used to request a particular format. On Wayland they are usually
fixed at 8/8/8.

#### Physical Size <a name="monitor_size"></a>

```c
int widthMM, heightMM;
plfwGetMonitorPhysicalSize(monitor, &widthMM, &heightMM);
```

Values are in millimeters. Many backends cannot obtain the actual size and return 0;
do not divide by a zero value.

#### Content Scale <a name="monitor_scale"></a>

```c
float xscale, yscale;
plfwGetMonitorContentScale(monitor, &xscale, &yscale);
```

This is the system scale factor (for example, 1.5 at 150% scaling on Windows). It
converts between window size (logical pixels) and framebuffer size (physical pixels).
Scale may change at runtime, triggering a monitor callback and a window content-scale
callback.

#### Virtual Position <a name="monitor_pos"></a>

```c
int xpos, ypos;
plfwGetMonitorPos(monitor, &xpos, &ypos);
```

This is the monitor's upper-left position in the virtual desktop, with the upper-left
of the primary monitor as the origin (the primary monitor has `x = y = 0`). On Wayland,
the value comes from the compositor's `wl_output.geometry`; many compositors report
`0,0` for every monitor, so do not assume multiple monitors have nonzero offsets.

#### Work Area <a name="monitor_workarea"></a>

```c
int xpos, ypos, width, height;
plfwGetMonitorWorkarea(monitor, &xpos, &ypos, &width, &height);
```

This is the usable rectangle after excluding the taskbar, top bar, or Dock. It is
useful when positioning a "borderless fullscreen" window.

#### Readable Name <a name="monitor_name"></a>

```c
const char* name = plfwGetMonitorName(monitor);
```

Examples include `Generic PnP Monitor` on Windows and `weston headless` on Weston. The
pointer is owned by the library.

#### User Pointer <a name="monitor_userptr"></a>

```c
plfwSetMonitorUserPointer(monitor, pointer);
void* pointer = plfwGetMonitorUserPointer(monitor);
```

Store your own structure to identify a monitor in callbacks.

#### Gamma <a name="monitor_gamma"></a>

```c
plfwSetGamma(monitor, 1.0f);                 // linear
const PLFWgammaramp* ramp = plfwGetGammaRamp(monitor);
plfwSetGammaRamp(monitor, ramp);
```

`PLFWgammaramp` contains three `unsigned short` arrays (red, green, and blue) and a
length. `plfwSetGamma` generates an approximately linearized curve for the requested
gamma value, which is more convenient than constructing a ramp manually.

Support: Win32 implements gamma. Wayland has no gamma concept:
`plfwGetGammaRamp` reports `PLFW_FEATURE_UNAVAILABLE` and returns `NULL`;
`plfwSetGamma` returns immediately if it cannot get the original ramp. The window does
not crash, but the setting has no effect. Treat gamma as optional and skip it if the
query fails.

### Window Monitor <a name="window_monitor"></a>

```c
PLFWmonitor* monitor = plfwGetWindowMonitor(window);
```

This returns `NULL` for a windowed window and a monitor handle for a fullscreen window.
Note that "borderless fullscreen" is still an ordinary window with decorations removed:
`plfwGetWindowMonitor` returns `NULL` for it. See
[Borderless Fullscreen](#window_windowed_full_screen).

### Fullscreen Windows <a name="window_full_screen"></a>

```c
PLFWmonitor* monitor = plfwGetPrimaryMonitor();
const PLFWvidmode* mode = plfwGetVideoMode(monitor);

plfwWindowHint(PLFW_REFRESH_RATE, mode->refreshRate);
PLFWwindow* window = plfwCreateWindow(mode->width, mode->height, "Full screen",
                                     monitor, NULL);
```

The fullscreen window's dimensions become the desired video mode; the backend selects
the closest supported mode. Do not allocate a video-mode array yourself; use
`plfwGetVideoMode`.

Switch modes at runtime:

```c
plfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height,
                     mode->refreshRate);
plfwSetWindowMonitor(window, NULL, x, y, width, height, 0);   // back to windowed mode
```

### Borderless Fullscreen <a name="window_windowed_full_screen"></a>

```c
plfwWindowHint(PLFW_DECORATED, PLFW_FALSE);
PLFWwindow* window = plfwCreateWindow(sw, sh, "Borderless", NULL, NULL);
plfwSetWindowPos(window, 0, 0);
plfwSetWindowSize(window, sw, sh);
```

Benefits: fast transitions, coexistence with ordinary windows, and flexible placement
across multiple monitors. The tradeoff is that it remains a windowed window:
`plfwGetWindowMonitor` returns `NULL`, whether it covers the taskbar depends on the
backend and user settings, and it cannot request an exclusive refresh rate through an
explicit display-mode switch.
