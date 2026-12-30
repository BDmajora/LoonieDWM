# Windows behaviour

Rules seen from outside on Windows 11 build 26300. This page is the short form. The full list, with the test for each rule, is in [`DWM.md`](../src/media/doc/DWM.md). The rules for games are in [`WDDM.md`](../src/media/doc/WDDM.md).

## Calls of `dwmapi.dll`

- Attribute 39 of `DwmSetWindowAttribute` makes the window's pixels count with their transparency. It is not a material.
- `DwmAttachMilContent` and its relatives always fail with `DWM_E_COMPOSITIONDISABLED`. `DwmShowContact`, `DwmEnableMMCSS` and `DwmEnableComposition` always succeed. None of them looks at its arguments.

## Cloaked windows

- A window takes the windows it owns with it. The event comes for the window first, then for each owned window whose state changed.
- Showing, hiding or destroying a cloaked window sends no cloak event.

## Protected windows and captures

- All ways to read the screen agree. `WDA_MONITOR` is black in the shape of the window. `WDA_EXCLUDEFROMCAPTURE` shows what is below.
- A program can always read its own window.
- A process duplicates a monitor once. Four processes can do so at the same time; the fifth is refused until one ends.

## Several monitors

- Each monitor flips only for its own changes, in both directions.
- A game on one monitor does not set the pace of the others.

## DirectComposition

- Round corners of a clip are cut one by one, for drawing and for input. A radius larger than the clip keeps its size.
- Input goes by the top-left corner of the pixel. Transparent content still takes input.
- The compositor clock remembers 300 frames. An idle compositor makes none.

## Magnifier

- A lens leaves itself out, shows protected windows black and samples without smoothing.
- Full screen zoom shows in screen captures, but not when a program reads a window.

## Transitions

| Transition | Time | Form |
|---|---|---|
| Maximize and back | 250 ms | cubic-bezier(1, 0.07, 0, 0.55) |
| Minimize | about 200 ms | accelerates toward the task button |
| Open | about 250 ms | grows from 0.9 and fades in |
| Close | about 150 ms | shrinks to 0.96 and fades out |

## Desktop switch

- The foreground window loses the focus and gets it back later. It stays visible and is not cloaked.
- `DwmFlush` returns at once on a hidden desktop, while presents still run at the pace of the monitor.

## Rules used for measuring

- A check that fails on Windows is a wrong check.
- One run is not a rule. Values that differ between runs are written down as differing.
- When Windows does not answer, the gap is marked `INFO_NEEDED` instead of guessed.
