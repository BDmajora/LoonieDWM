# Status

State on 29 December 2026.

## In short

- The tested parts agree with Windows 11, except for the differences below.
- Some parts are missing, mostly private calls whose arguments nobody outside Microsoft knows.
- **It is not proven on real graphics cards.**

## What has been shown

| Check | Result |
|---|---|
| Programs around the compositor, final build | 237 programs, 1 with failures: the winetest `dxgi` |
| Kernel log of these runs | One assertion fired, in the thumbnail code; fixed, and the affected set run again without one |
| Host tests of the whole tree | 1,170 programs, 1 failed: `ntfs.read_position`, which is not graphics |
| Builds | amd64, i386 and arm64. Only amd64 ran, with 32-bit and 64-bit programs |
| cppcheck, clang-tidy | Only false positives left. GCC's analyzer was not available |

Results of single tests on Windows 11, before and after are in [`DWM.md`](../src/media/doc/DWM.md).

The winetest `dxgi` has 81 failures, against 6 on Windows 11. They mostly concern full screen on a display with a single mode.

## Missing

| Feature | State |
|---|---|
| Private DirectComposition calls: relative size and offset, interaction, content protection | Missing. Not public |
| Private `dwmapi` calls: visual of several windows, call 164, captures | Answer, but do nothing. No arguments are known that Windows accepts |
| Transition requests of programs | Answered, not animated |
| Overlay planes and direct output with HDR | Off while HDR is on |
| Turned monitors | Composed, never shown directly |
| Input transform of the magnifier | Missing. Windows gives it only to programs with special rights |
| Taskbar thumbnails and peek | The compositor supports them, LiberNT's taskbar does not use them yet |
| YUV swap chains | Missing |

## Different on purpose

| Subject | LiberNT | Windows 11 |
|---|---|---|
| Captions, materials, shadows, opening and closing windows | Follow the active theme | Fixed |
| Composition surfaces | Smoothed when scaled | Nearest pixel, on the test machine |
| Exclusive full screen from WDDM 2.4 on | The game gets the monitor while HDR is off, because its picture arrives sooner | The compositor keeps it |
| A lens as a top-level window | Shows its picture | Stays empty |

Some oddities of Windows are not copied. They are listed in [`DWM.md`](../src/media/doc/DWM.md).

## Not proven

- **Any real card**: real overlay planes, direct output by a vendor's driver, speed, and the time from input to light.
- **Direct output of borderless games against Windows.** Windows never lent the emulated card's monitor to a game, so this part follows LiberNT's own design.
- **Variable refresh rate** and **HDR by eye**.

## Open questions

- Screen duplication looks for a new picture every 16 ms instead of waiting for the compositor.
- `EnableMouseInPointer` works only for DirectComposition input.
- A process of lower integrity may open one of higher integrity where Windows refuses. This is in the kernel, not in the compositor.
