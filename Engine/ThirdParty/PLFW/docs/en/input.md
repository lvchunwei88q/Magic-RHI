# Input Guide <a name="input_guide"></a>

Input has two parts: events (callbacks that notify you asynchronously when something
happens) and state (query functions for asking what is currently pressed). Both describe
user actions only; input is not coupled to any graphics API.

## Events <a name="events"></a>

Events are dispatched by `plfwPollEvents`, `plfwWaitEvents`, and
`plfwWaitEventsTimeout`. If you do not call one of these, you will not receive
callbacks. See [Event Order](intro.md#event_order) for dispatch ordering.

```c
plfwPollEvents();            // process pending events and return immediately
plfwWaitEvents();            // sleep until an event arrives
plfwWaitEventsTimeout(0.5);  // sleep for at most 0.5 seconds
```

Wake a `plfwWaitEvents` call from another thread with `plfwPostEmptyEvent`.

## Keyboard Input <a name="input_keyboard"></a>

### Key Events <a name="input_key"></a>

```c
void keyCallback(PLFWwindow* window, int key, int scancode, int action, int mods);

plfwSetKeyCallback(window, keyCallback);
```

- `key`: a physical, layout-independent key constant (`PLFW_KEY_A` … `PLFW_KEY_Z`,
  `PLFW_KEY_ESCAPE`, `PLFW_KEY_F1`, etc.); see [key definitions](../../include/PLFW/plfw3.h).
- `scancode`: the platform's raw scan code. Win32 uses PS/2 set 1 scan codes; Wayland
  uses evdev codes.
- `action`: `PLFW_PRESS`, `PLFW_REPEAT`, or `PLFW_RELEASE`.
- `mods`: a bit field containing `PLFW_MOD_SHIFT`, `PLFW_MOD_CONTROL`, `PLFW_MOD_ALT`,
  `PLFW_MOD_SUPER`, `PLFW_MOD_CAPS_LOCK`, and `PLFW_MOD_NUM_LOCK`.

By default, holding a key generates repeated `PLFW_REPEAT` events at the system repeat
rate. For edge-triggered actions, handle only `PLFW_PRESS`:

```c
if (action == PLFW_PRESS)
    togglePause();
```

To check whether a key is held, use `plfwGetKey`:

```c
if (plfwGetKey(window, PLFW_KEY_W) == PLFW_PRESS)
    moveForward();
```

This state is updated after event dispatch, so query it after calling
`plfwPollEvents`.

The `PLFW_STICKY_KEYS` input mode prevents a release from being missed. When set to
`PLFW_TRUE`, each newly pressed key retains a press state until it is read by
`plfwGetKey`.

### Text Input <a name="input_char"></a>

```c
void charCallback(PLFWwindow* window, unsigned int codepoint);
plfwSetCharCallback(window, charCallback);
```

`codepoint` is a Unicode code point (UTF-32), processed according to the keyboard
layout, Shift, dead keys, and input-method composition. **Do not assemble text from key
events**: `PLFW_KEY_A` may produce "q" on another layout, and input-method composition,
emoji, and Chinese text cannot be represented by key events.

To distinguish text entered through an input method from direct key input, use
`plfwSetCharModsCallback`, which also provides `mods`.

### Key Names and Scan Codes <a name="input_key_name"></a>

```c
const char* name = plfwGetKeyName(PLFW_KEY_A, 0);   // name in the current layout
int scancode = plfwGetKeyScancode(PLFW_KEY_Q);
```

`plfwGetKeyName` returns the character printed on that key in the current keyboard
layout (for example `"a"`, `"q"`, or `"ä"`). It returns `NULL` when layout information
is unavailable. This is useful for key-binding interfaces: display the layout-specific
name, but store the layout-independent `key` or `scancode`.

### Modifier Lock Keys <a name="input_mods"></a>

When the `PLFW_LOCK_KEY_MODS` input mode is enabled, `mods` includes
`PLFW_MOD_CAPS_LOCK` and `PLFW_MOD_NUM_LOCK`. These are omitted by default because many
games use `mods` as a mask of ordinary modifier keys.

## Mouse Input <a name="input_mouse"></a>

### Cursor Position <a name="cursor_pos"></a>

```c
double x, y;
plfwGetCursorPos(window, &x, &y);
plfwSetCursorPos(window, x, y);
```

Coordinates are logical screen coordinates with the origin at the upper-left of the
content area. They are floating point to support subpixel smoothing. Positions outside
the window may also be reported (for example, while dragging with a button held). On
Wayland, new positions are reported only while the pointer is over the window and the
client has pointer focus. `plfwSetCursorPos` reports `PLFW_FEATURE_UNAVAILABLE` because
`wl_pointer` has no request for warping the pointer.

### Cursor Modes <a name="cursor_mode"></a>

```c
plfwSetInputMode(window, PLFW_CURSOR, PLFW_CURSOR_DISABLED);
```

Mode | Behavior
--- | ---
`PLFW_CURSOR_NORMAL` | Visible and moves freely
`PLFW_CURSOR_HIDDEN` | Hidden, but its position continues to follow physical mouse movement
`PLFW_CURSOR_DISABLED` | Hidden and effectively locked: physical movement does not cause position jumps, so deltas can control the view
`PLFW_CURSOR_CAPTURED` | Hidden and confined to the window when supported by the backend

`PLFW_CURSOR_DISABLED` is the standard approach for FPS camera control: read the
difference from `plfwGetCursorPos` and use `plfwSetCursorPos` to reset it. Wayland uses
the `relative-pointer` protocol; if the compositor does not support it, the mode falls
back to `PLFW_CURSOR_HIDDEN`.

### Raw Mouse Motion <a name="raw_mouse_motion"></a>

```c
if (plfwRawMouseMotionSupported())
    plfwSetInputMode(window, PLFW_RAW_MOUSE_MOTION, PLFW_TRUE);
```

When enabled, this provides motion without system pointer acceleration or precision
adjustments, which is useful for first-person controls. If unsupported,
`plfwRawMouseMotionSupported` returns `PLFW_FALSE` and setting the mode has no effect.

### Cursor Objects <a name="cursor_object"></a>

```c
PLFWcursor* cursor = plfwCreateStandardCursor(PLFW_HRESIZE_CURSOR);
plfwSetCursor(window, cursor);
plfwDestroyCursor(cursor);
```

You create and destroy each `PLFWcursor*`. A window borrows a cursor assigned to it; it
does not own it. Pass `NULL` to `plfwSetCursor` to restore the system default arrow.
Multiple windows can share a cursor object.

### Standard Cursors <a name="cursor_standard"></a>

```c
PLFW_ARROW_CURSOR, PLFW_IBEAM_CURSOR, PLFW_CROSSHAIR_CURSOR,
PLFW_POINTING_HAND_CURSOR, PLFW_RESIZE_EW_CURSOR, PLFW_RESIZE_NS_CURSOR,
PLFW_RESIZE_NWSE_CURSOR, PLFW_RESIZE_NESW_CURSOR, PLFW_RESIZE_ALL_CURSOR,
PLFW_NOT_ALLOWED_CURSOR, PLFW_HRESIZE_CURSOR, PLFW_VRESIZE_CURSOR
```

Choose one of these shapes from the standard cursor enumeration
([shape definitions](../../include/PLFW/plfw3.h)) with `plfwCreateStandardCursor`.
Creation may fail with `PLFW_CURSOR_UNAVAILABLE` if the cursor theme does not contain
the shape, so provide a fallback.

### Custom Cursors <a name="cursor_custom"></a>

```c
PLFWimage image;
image.width = 32; image.height = 32; image.pixels = rgba;   // RGBA8, rows top to bottom
PLFWcursor* cursor = plfwCreateCursor(&image, 1, 1);        // hotspot at (1, 1)
```

The hotspot must be inside the image. Wayland's `wl_cursor` can use only pixels
provided through `wl_shm`; if creation fails, fall back to a standard cursor.

### Cursor Enter and Leave <a name="cursor_enter"></a>

```c
void cursorEnterCallback(PLFWwindow* window, int entered);
```

`entered` is `PLFW_TRUE` when the pointer enters the content area and `PLFW_FALSE` when
it leaves. On Wayland, only a window with pointer focus receives these events.

### Mouse Buttons <a name="input_mouse_button"></a>

```c
void mouseButtonCallback(PLFWwindow* window, int button, int action, int mods);
```

`button` is a value such as `PLFW_MOUSE_BUTTON_LEFT` (1), `MIDDLE` (3), or `RIGHT` (2);
see [button definitions](../../include/PLFW/plfw3.h). `action` is either
`PLFW_PRESS` or `PLFW_RELEASE`; mouse buttons do not repeat.

Query held state with `plfwGetMouseButton`, with semantics like `plfwGetKey`.
`PLFW_STICKY_MOUSE_BUTTONS` ensures that a press is not missed.

### Scrolling <a name="scrolling"></a>

```c
void scrollCallback(PLFWwindow* window, double xoffset, double yoffset);
```

A positive `yoffset` means up / forward. Touchpads can report fractional offsets. Some
platforms (Wayland's `axis_value120`, for example) report 120 units per wheel step;
PLFW normalizes this to a floating-point value where one step is 1.

## Joysticks <a name="joysticks"></a>

Joysticks are global objects, not associated with a window. They are identified by an
integer `jid` from 0 to 15. Use `plfwJoystickPresent` to check whether a slot contains a
device.

```c
for (int jid = PLFW_JOYSTICK_1; jid <= PLFW_JOYSTICK_LAST; jid++)
{
    if (!plfwJoystickPresent(jid))
        continue;
    printf("%d: %s\n", jid, plfwGetJoystickName(jid));
}
```

### Axes <a name="joystick_axis"></a>

```c
int count;
const float* axes = plfwGetJoystickAxes(jid, &count);
```

Each axis is normalized to `[-1, 1]` (trigger-like axes may use `[0, 1]`). Which axis
represents X or Y depends on the device; ordering is not guaranteed. Use
[gamepad](#gamepad) support for consistent semantics across devices.

### Buttons <a name="joystick_button"></a>

```c
int count;
const unsigned char* buttons = plfwGetJoystickButtons(jid, &count);
```

Each element is `PLFW_PRESS` or `PLFW_RELEASE`. Button ordering is not standardized
across devices.

### Hats <a name="joystick_hat"></a>

```c
int count;
const unsigned char* hats = plfwGetJoystickHats(jid, &count);
```

Each element is a bit mask combining `PLFW_HAT_UP`, `PLFW_HAT_RIGHT`,
`PLFW_HAT_DOWN`, and `PLFW_HAT_LEFT`. When the `PLFW_JOYSTICK_HAT_BUTTONS`
initialization hint is `PLFW_TRUE` (the default), a hat is also reported as
`PLFW_GAMEPAD_BUTTON_DPAD_*` buttons in the button array.

### Names and GUIDs <a name="joystick_name"></a>

```c
const char* name = plfwGetJoystickName(jid);
const char* guid = plfwGetJoystickGUID(jid);
```

The name is human-readable; the GUID is a stable hexadecimal identifier in SDLR format
for persistent configuration. Both strings are owned by the library.

### User Pointer <a name="joystick_userptr"></a>

```c
plfwSetJoystickUserPointer(jid, myState);
```

The pointer is stored by `jid`, so it may become associated with the wrong device if a
device is assigned a different slot. Validate the GUID as well.

### Connection Events <a name="joystick_event"></a>

```c
void joystickCallback(int jid, int event);
plfwSetJoystickCallback(joystickCallback);
```

`event` is `PLFW_CONNECTED` or `PLFW_DISCONNECTED`. A disconnected `jid` is reused, so
clean up state by `jid` when it disconnects and do not retain pointers to the device.

On Linux, the Wayland backend reads devices through `/dev/input` (evdev); on Windows it
uses XInput. Both require the process to have device-access permissions, which are often
unavailable in containers.

## Gamepads <a name="gamepad"></a>

A gamepad is a joystick with a standard mapping: the mapping table assigns a device's
axes and buttons to semantic locations, allowing the same code to work with Xbox, DS4,
Switch Pro, and other controllers.

```c
if (plfwJoystickIsGamepad(jid))
{
    PLFWgamepadstate state;
    if (plfwGetGamepadState(jid, &state))
        use(state);
}
```

### Axes <a name="gamepad_axes"></a>

The indices in `state.axes[]` are `PLFW_GAMEPAD_AXIS_LEFT_X/Y`,
`RIGHT_X/Y`, `LEFT_TRIGGER`, and `RIGHT_TRIGGER`.

### Buttons <a name="gamepad_buttons"></a>

The indices in `state.buttons[]` are `A`, `B`, `X`, `Y`, `LEFT_BUMPER`,
`RIGHT_BUMPER`, `BACK`, `START`, `GUIDE`, `LEFT_THUMB`, `RIGHT_THUMB`, and
`DPAD_UP/RIGHT/DOWN/LEFT`. Values are `PLFW_PRESS` or `PLFW_RELEASE`.

### Mappings <a name="gamepad_mapping"></a>

```c
plfwUpdateGamepadMappings(mappingString);
```

`mappingString` contains one or more lines in SDL_GameControllerDB format
(`guid,name,axes...`, separated by `\n`). The function returns the number of mappings
successfully added. Built-in mappings cover common devices; mappings for private or new
devices can be appended at runtime. Query the same `jid` again to get its standardized
state.

## Time <a name="time"></a>

```c
double seconds = plfwGetTime();
uint64_t ticks = plfwGetTimerValue();
uint64_t freq  = plfwGetTimerFrequency();
```

`plfwGetTime` returns seconds elapsed since `plfwInit`, as a double-precision value;
`plfwSetTime` resets it. `plfwGetTimerValue` and `plfwGetTimerFrequency` provide the
raw high-resolution counter and its frequency, useful for computing deltas without
accumulated floating-point precision loss.

All three can be called from any thread and are monotonic (unaffected by system clock
adjustments). Wayland uses `CLOCK_MONOTONIC`; Win32 uses `QueryPerformanceCounter`.

## Clipboard <a name="clipboard"></a>

```c
plfwSetClipboardString(window, "text");
const char* text = plfwGetClipboardString(window);
```

The clipboard supports UTF-8 plain text only, using
`text/plain;charset=utf-8`. The pointer returned by `plfwGetClipboardString` remains
valid until the next clipboard operation.

On Wayland, clipboard access requires a `wl_data_device` on a `wl_seat`. **If the
compositor provides no seat or no `wl_data_device_manager`, these calls report
`PLFW_FEATURE_UNAVAILABLE` rather than crashing**, and return `NULL` when reading or do
nothing when writing. Pass `NULL` when there is no window; Wayland then cannot select a
`wl_surface`, and reports the same error.

## File Drops <a name="path_drop"></a>

```c
void dropCallback(PLFWwindow* window, int count, const char** paths);
plfwSetDropCallback(window, dropCallback);
```

`paths` is an array of UTF-8 absolute paths valid only for the duration of the callback;
copy any paths you need to keep. Windows uses `WM_DROPFILES`; Wayland uses
`text/uri-list` through `wl_data_device`. No file-drop events are received when the
Wayland compositor does not provide a data device.
