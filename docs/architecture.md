# Architecture

## From a window to the monitor

```mermaid
flowchart TD
    GDI[GDI programs] -->|draw into the window's picture| W
    DX["Direct3D swap chains"] -->|shared buffers| W
    DC["DirectComposition, dcomp.dll"] -->|commits| W
    API["dwmapi.dll: attributes, thumbnails, timing"] --> W
    MAG["magnification.dll"] --> W
    W["win32k: pictures, order, changes, transitions"] -->|one frame description| DWM["dwm.exe: draws with Direct3D 11"]
    DWM -->|flip, one swap chain for each monitor| DXG[dxgkrnl.sys]
    DX -->|borderless game: the monitor is lent| DXG
    DXG --> MON[Monitors]
```

`win32k` owns everything that must survive a crash of the compositor: the picture of each window, the order, the changes, thumbnails, DirectComposition objects and protected windows. `dwm.exe` fetches one description of the desktop for each frame, draws it and flips. If `dwm.exe` dies, it is started again and nothing is lost.

| Part | Files to start with |
|---|---|
| Pictures, order, changes, transitions | `win32k/user/ntuser/composition.c` |
| Screen captures, protected windows | `ntuser/capture.c`, `gdi/ntgdi/bitblt.c` |
| Thumbnails, iconic pictures, peek | `ntuser/thumbnail.c`, `ntuser/iconic.c` |
| Magnifier | `ntuser/magnify.c`, `dll/win32/magnification` |
| Compositor clock | `ntuser/frameclock.c`, `dcomp/clock.c` |
| DirectComposition | `dll/directx/wine/dcomp`, `ntuser/dcomposition.c`, `dwm/visualtree.cpp` |
| Loop and drawing | `dwm/dwm.c`, `dwm/gpud3d.cpp`, `dwm/gpueffect.cpp` |
| Description of a frame | `sdk/include/libernt/dwmframe.h`, `dwmdamage.h` |

## One frame

```mermaid
sequenceDiagram
    participant P as Program
    participant K as win32k
    participant D as dwm.exe
    participant G as dxgkrnl
    P->>K: draws or presents
    K->>D: wakes it
    D->>K: fetches the frame
    K-->>D: windows, changed parts, commits
    D->>D: draws only the changed parts
    D->>G: flips the monitors that changed
    D->>K: acknowledges
    K-->>P: buffers are free, DwmFlush returns
```

## Changed parts

`win32k` sends up to twelve changed rectangles. Each one says whether the shadow around it changed too. Rectangles are joined only when that adds no pixel, or when the list is full. A monitor without a changed part is not flipped, so a game on one monitor leaves the others alone.

## Who draws a game

```mermaid
flowchart TD
    F[New frame of a game] --> E{Exclusive full screen?}
    E -->|Yes| X[The game flips its own buffers]
    E -->|No| B{Fills a monitor, nothing above it, plain colours?}
    B -->|Yes| L[The monitor is lent to the window. It flips and may tear]
    B -->|No| O{Overlay plane free, and HDR off?}
    O -->|Yes| V[The card shows the window over the desktop]
    O -->|No| C[dwm.exe draws it with the rest]
    L -->|A window appears above it| C
    C -->|The window goes away| L
```

A lent monitor returns as soon as something appears above the game. Only that monitor is then drawn again.

## Sharing between programs

Swap chain buffers, fences, keyed mutexes and composition surfaces travel as NT handles. The kernel checks the access when a handle is opened. A sandboxed program can use a handle that it was given, but cannot open another process to take one. `dxgi/sandbox_sharing` tests this for low integrity, restricted and app container processes.

## Secure desktop

A desktop switch takes all monitors back, exclusive games included. Windows of the hidden desktop stay visible to their programs. Presents go on at the pace of the monitor, and waits for the compositor return at once.
