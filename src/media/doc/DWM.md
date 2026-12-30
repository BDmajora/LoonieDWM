# Desktop Window Manager

What the compositor of LiberNT does, what was measured on Windows 11 to get there, and what is missing. The game path (full screen, borderless, direct scanout, pacing) is in `WDDM.md`.

## Parts

| Part | Where |
|---|---|
| Window pictures, order, damage, transitions, captures | `subsystems/win/win32k/user/ntuser/composition.c` |
| Screen captures and protected windows | `ntuser/capture.c`, `gdi/ntgdi/bitblt.c` |
| Thumbnails, iconic pictures, peek | `ntuser/thumbnail.c`, `ntuser/iconic.c` |
| Magnifier | `ntuser/magnify.c`, `dll/win32/magnification` |
| Compositor clock | `ntuser/frameclock.c`, `dcomp/clock.c` |
| DirectComposition objects, input sinks | `ntuser/dcomposition.c`, `dll/directx/wine/dcomp` |
| Client interface | `dll/win32/dwmapi` |
| Drawing | `base/system/dwm`: `dwm.c` (loop), `gpud3d.cpp` (Direct3D 11), `visualtree.cpp` (DirectComposition), `gpueffect.cpp` (filters) |

`win32k` keeps the pictures and hands `dwm.exe` one description of all windows per frame. `dwm.exe` draws them and flips, or lends the monitor to a game. If `dwm.exe` dies it is started again and the pictures survive.

## Tests

The same test program ran on both systems. Checks / failures; build 26300 of Windows 11 in a virtual machine without a graphics card. "Before" is LiberNT without the change of that test.

| Test | Windows 11 | LiberNT before | LiberNT after |
|---|---|---|---|
| `dwmstack/thumbnail` | 203/0 | 169/136, first version | 203/0 |
| `dwmstack/shared_thumbnail` | 151/0 | crash | 151/0 |
| `dwmstack/iconic` (64-bit) | 344/0 | not run | 344/0 |
| `dwmstack/colorization` | 85/0 | not run | 85/0 |
| `dwmstack/client_calls` | 132/0 | 132/49 | 132/0 |
| `dwmstack/client_alpha` | 34/0 | 34/9 | 34/0 |
| `dwmstack/private_calls` (64-bit) | 697/0 | 58/34, first version | 697/0 |
| `dwmstack/window_attributes` | 688/0 | 676/216 | 688/0 |
| `dwmstack/desktop_switch` | 172/0 | 83/22, first version | 172/0 |
| `dwmstack/protected_windows` | 587/0 | failed, count not kept | 587/0 |
| `dwmstack/protected_snapshot` | 12/0 | 2 failures | 12/0 |
| `dwmstack/cloak_events` | 128/0 | 56/11, first version | 128/0 |
| `dwmstack/maximize_transition` | n/a, drives LiberNT's clock; the curve was measured there | 38/14 | 56/0 |
| `dcomp/effects` | 940/0 | 17/13 | 940/0 |
| `dcomp/compositor_clock` (64-bit) | 294/0 | 7/5 | 409/0 |
| `dcomp/transform3d` | 189/0 | 10/1 | 189/0 |
| `dcomp/transform_parent` | 33/0 | 33/13 | 33/0 |
| `dcomp/visual_modes` | 266/0 | 214/53 | 266/0 |
| `dcomp/animated_neighbours` | 43/0 | 43/18 | 43/0 |
| `dcomp/visual_input` (64-bit) | 651/0 | 651/14 for the round clips | 651/0 |
| `dcomp/surface_scroll` | 55/0 | 55/18 | 55/0 |
| `dcomp/virtual_surface` | 134/0 | 27/20 | 134/0 |
| `dcomp/surface_from_handle` | 70/0 | 22/12 | 70/0 |
| `dcomp/surface_from_hwnd` | 52/0 | 21/13 | 52/0 |
| `composition/late_read_frame`, monitor of the compositor taken | n/a (host-native) | 6 frames, all whole | 4 frames, 1 whole |
| `composition/damage_list` | n/a (host-native) | new | passes |
| `dxgi/sandbox_sharing` | 160/0 | 148/12 | 160/0, 3 todo |
| `dxgi/duplication_protection` | 48/0 | 32/5, first version | 48/0 |
| `magnification/Capture` (64-bit) | 249/0 | crash | 255/0 |
| `dxgi/duplication_limits` | 164/0 | not run | 164/0 |
| `dcomp/surface_handle` (64-bit) | 70/0 | 69/1 | 70/0 |
| `dxgi/factory_media` | 124/0 | 76/4 | 100/0, YUV chains only traced |
| `user32/StaticEdge` | 432/0 | 432/54 | 432/0 |
| `wddm/neighbours` (emulated card) | no failure, 2089380 checks | 1169457/1 | 1184183/0 |
| `wddm/borderless` after `neighbours` | no failure | 20 failures | 27829/0 |
| `user32/WindowDisplayAffinity` | 57/0, 55/7 before its correction | not run | 57/0 |

The final build ran 237 test programs around the compositor on 29 December 2026: the emulated card with nine tests, all of `dwmstack`, `dcomp`, `dxgi` and `magnification`, and parts of `d3d12`, `user32` and `gdi32`. One has failures, the winetest `dxgi` with 81, mostly full screen on a display with a single mode; Windows 11 has 6 there. One assertion fired although every check passed: a visual of several windows has no properties, and `IntThumbnailSetProperties` wants some. That is fixed, and `dwmstack` ran again without one. Of the 1170 host tests, `ntfs.read_position` fails. amd64, i386 and arm64 build; only amd64 ran.

cppcheck and clang-tidy went over all changed files and left only false positives. GCC's analyzer was not available: there is no GCC build directory.

`cloak_events` waited wrongly for the events in its first version, which is why its count before is lower.

## Measured on Windows 11

### Client calls

- Attribute 39 of `DwmSetWindowAttribute` makes the client pixels count with their alpha. It is not a material. Attribute 40 takes eight bytes and only zero was accepted: INFO_NEEDED.
- `DwmAttachMilContent`, `DwmDetachMilContent`, `DwmGetGraphicsStreamClient` and `DwmGetGraphicsStreamTransformHint` always return `DWM_E_COMPOSITIONDISABLED`; `DwmSetPresentParameters`, `DwmSetDxFrameDuration` and `DwmModifyPreviousDxFrameDuration` always `E_NOTIMPL`; `DwmShowContact`, `DwmEnableMMCSS` and `DwmEnableComposition` always `S_OK`. No argument is looked at.
- `DwmGetUnmetTabRequirements` answers 1 for every window, invalid ones too, and reads no more than its output pointer.

### Cloaking

- A window takes the windows it owns with it. `EVENT_OBJECT_CLOAKED` and `EVENT_OBJECT_UNCLOAKED` come for the window first and then for every owned one whose state changed, also while they are hidden, never twice for the same state.
- Uncloaking the owner uncloaks owned windows that were cloaked on their own. Showing, hiding and destroying a cloaked window send neither event. A child window gives `ERROR_INVALID_HANDLE`.

### Captures and protected windows

- `BitBlt`, `StretchBlt`, `AlphaBlend`, `TransparentBlt`, `PlgBlt`, `MaskBlt`, `GetPixel`, a display DC and desktop duplication all show the same: `WDA_MONITOR` is black in the shape of the window, `WDA_EXCLUDEFROMCAPTURE` shows what is below.
- Under a translucent window the capture has the blend of that. Cloaked windows do not count.
- The owner reads its own window. Another program's `BitBlt` from the window fails, `PrintWindow` without flags succeeds without drawing, with `PW_RENDERFULLCONTENT` it draws black.
- Duplication reports masked content only while a part of a protected window is really visible.

- A process duplicates a monitor once: a second try gives `E_INVALIDARG`, also with another device or factory. Four processes can duplicate it, the fifth gets `DXGI_ERROR_NOT_CURRENTLY_AVAILABLE`. A slot is free again when its process ends. `DuplicateOutput1` gives `DXGI_ERROR_UNSUPPORTED` to a thread that is not aware of the DPI per monitor, version 2.

### Several monitors

- Each monitor flips only for its own changes: a game on one leaves the others alone.
- LiberNT sends `dwm.exe` a list of up to twelve changed parts (`dwmdamage.h`), each with or without a shadow around it. One rectangle around everything, as before, reached into the neighbour.
- A monitor that a game gives back is drawn again alone. While a game has the main monitor the compositor keeps its picture and draws only what changed on the others.

### Window borders

- With `WS_EX_STATICEDGE` the window's own `WS_EX_WINDOWEDGE` decides. New overlapped windows have both and keep the full border. Popups and children lose the raised edge and get one pixel instead. `AdjustWindowRectEx` goes by the style only.

### Desktop switch

- The old foreground window gets `WM_KILLFOCUS`, `WM_ACTIVATE` and `WM_ACTIVATEAPP` when its desktop goes away, and the reverse when it returns. It stays visible and is not cloaked.
- On a hidden desktop `DwmFlush` returns at once, presents still run at the pace of the monitor, DirectComposition commits complete at once and full screen state is kept.

### Sharing between programs

- Shared handles, fences, keyed mutexes, composition surfaces and duplication work from low integrity, restricted and app container processes when the handle was given to them.
- They cannot open the parent to copy handles, make a composition target for a window of another process, or set attributes on a window of higher integrity.

### DirectComposition

- A clip's round corners are cut one by one, for drawing and for input. A radius larger than the clip keeps its size. The edges of a rectangle clip are out of sight until they are set.
- Input goes by the top-left corner of the pixel. Transparent content takes input; a visual without a sink hides what is below it.
- The clock knows monitors 0 to 2 as ids and remembers 300 frames. An idle compositor makes no frames.

### Magnifier

- A lens leaves itself out, shows protected windows black, samples without smoothing, and uses only the top-left corner of the source. Rotation is ignored.
- Full screen zoom goes from 1 to 4096 and is visible in screen captures but not in window DCs.

### Transitions

Screen reads every 30 to 50 ms, fitted to curves.

| Transition | Windows 11 | LiberNT |
|---|---|---|
| Maximize, restore from maximized | 250 ms, cubic-bezier(1, 0.07, 0, 0.55) | the same |
| Minimize, restore | about 200 ms, accelerating toward and decelerating from the task button | 200 and 250 ms, same form |
| Open | scale from 0.9 and fade, about 250 ms | the theme decides; 0.94 and 280 ms in the LiberNT theme, nothing without a theme |
| Close | scale to 0.96 and fade, about 150 ms | the theme decides; 0.95 and 160 ms |
| Popups without a caption | nothing | nothing |

## Deliberate differences

- Captions, materials, shadows and the open and close transitions follow the active theme.
- Composition surfaces are sampled linearly. Windows sampled them without smoothing on the test machine.
- Oddities of Windows that are not copied: a window that goes from `WDA_MONITOR` straight to `WDA_EXCLUDEFROMCAPTURE` stays black; a thumbnail keeps its old scale after the source changed size; peek ends after about 310 ms; turbulence is one pixel larger than asked; the 32-bit wait for the compositor clock does not work.
- A lens that is a top-level window shows its picture. On Windows it stays empty.

## Missing

- The `IDCompositionVisualPartner` calls for relative size and offset, interaction and content protection, and the serialized effect descriptions of `dcomp.dll`. They are not public.
- `DwmpUpdateSharedMultiWindowVisual`, private call 164, the captures of `dwmapi` and flag 2 of ordinal 147. INFO_NEEDED: no arguments are known that Windows accepts.
- Transition requests are answered but not animated.
- Overlay planes while HDR is on.
- Windows excluded from capture are black, not left out, in a capture of a magnified desktop.
- The input transform of the magnifier, which Windows gives only to programs with UI access.
- The taskbar of LiberNT uses neither thumbnails nor peek yet.
- Rotated outputs are composed, never shown directly.
- `DwmEnableMMCSS` changes no priority.

## Open leads

None of these has a test yet.

- `EnableMouseInPointer` works for composition sinks only.
- A process of lower integrity may open one of higher integrity in cases where Windows refuses. This is in the kernel.
- Desktop duplication looks for a new picture every 16 ms instead of waiting for the compositor.
- The host-native test `ntfs.read_position` stops in `KeAreApcsDisabled`, in the kernel's `io_x.h`.

## What a virtual machine cannot show

Real overlay planes, direct scanout by a vendor's driver, variable refresh rate, the latency from input to light, HDR by eye, and the speed on a real card.
