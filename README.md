# LoonieDWM

LoonieDWM is the Desktop Window Manager (DWM) work done in and for [LiberNT](https://github.com/LiberNT/LiberNT), gathered in one repository for future use in LoonieNT. The DWM is the part of Windows that turns all windows into one picture. The repository holds the compositor, its half in `win32k`, DirectComposition, the client libraries, and the tests that compare them with Windows 11.

It is the companion of [LoonieDX](https://github.com/BDmajora/LoonieDX), which holds the DirectX side, and [LoonieWDDM](https://github.com/BDmajora/LoonieWDDM), which holds the graphics kernel.

| | |
|---|---|
| **Status** | Source snapshot. It does not build alone; it needs a LiberNT-style SDK and build system |
| **Agrees with Windows 11** | In the cases tested, except for the differences and gaps in [Status](docs/status.md) |
| **Tested on** | Virtual machines, with the same test program on Windows 11 and LiberNT, and an emulated graphics card. **Not yet on real graphics cards** |
| **Based on** | LiberNT, [base commit](patches/libernt-base.txt) plus uncommitted work, 29 December 2026 |
| **Report** | [Technical report (PDF)](report/looniedwm-report.pdf) |

## What is included

| Part | What it does | Source |
|---|---|---|
| Compositor | `dwm.exe`: draws the windows with Direct3D 11, flips each monitor for its own changes | [`dwm`](src/base/system/dwm) |
| Window pictures | Order, changes, transitions, thumbnails, captures, magnifier, clock | [`win32k`](src/subsystems/win/win32k/user/ntuser) and [a patch](patches/graphics.patch) |
| DirectComposition | Visual trees, animations, 3D transforms, filter effects, input | [`dcomp`](src/dll/directx/wine/dcomp) |
| Client libraries | `dwmapi.dll`, `magnification.dll` | [`dwmapi`](src/dll/win32/dwmapi), [`magnification`](src/dll/win32/magnification) |
| Game path | Swap chains, direct output of borderless games, screen duplication | [`dxgi`](src/dll/directx/wine/dxgi), [`d3d11`](src/dll/directx/wine/d3d11), [`d3d12`](src/dll/directx/wine/d3d12) |
| Tests | Black-box tests, emulated graphics card with its drivers, host tests | [`rostests`](src/modules/rostests), [`host-tests`](src/submodules/host-tests) |

## Repository layout

| Path | Contents |
|---|---|
| `src/` | Sources at the same relative paths as in LiberNT |
| `patches/` | Changes to files that are not in `src/`, and the base commit |
| `vm/` | Virtual machine, Windows 11, trace and crash dump tools |
| `scripts/` | Refresh the snapshot, run the host tests |
| `docs/` | Architecture, measured Windows behaviour, testing, status |
| `report/` | The technical report |

## Quick start

The Python host tests need Python 3 and GCC, and no virtual machine:

```bash
python3 scripts/run-python-host-tests.py
```

The C host tests compile the real files, so they need a configured LiberNT tree:

```bash
scripts/run-c-host-tests.sh ~/libernt/output-Clang-amd64-debug /tmp/dwm-host-tests
```

Refresh the snapshot from a LiberNT checkout. This replaces `src/` and `patches/` and only reads the checkout:

```bash
scripts/sync-from-libernt.sh /path/to/LiberNT
```

To run the tests in a virtual machine, see [Testing](docs/testing.md).

## Documentation

| Document | Read it to |
|---|---|
| [Architecture](docs/architecture.md) | Learn how windows become one picture, and who draws a game |
| [Windows behaviour](docs/windows-behaviour.md) | Look up the rules measured on Windows 11 |
| [Testing](docs/testing.md) | Run the same test on this system and on Windows 11 |
| [Status](docs/status.md) | See what is missing, different on purpose or unproven |

## Credits and licences

- **LiberNT** and its contributors wrote the compositor this work started from, and much of its half in `win32k`. This work changes and extends them.
- **ReactOS** and **Wine** are the origin of much of the rest of the tree.
- **Microsoft**'s public headers and documentation define the interfaces.

The repository's [licence](LICENSE) is GPL-3.0. Every file keeps the licence in its own header. No Windows file is included, and no leaked source was used. AI tools were used for the code and the documents.

Windows, DirectX and Direct3D are trademarks of Microsoft. This project is not affiliated with Microsoft.
