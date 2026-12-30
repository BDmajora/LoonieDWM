# Testing

```mermaid
flowchart LR
    W[Ask Windows 11 with a test] --> F[Same test fails on LiberNT]
    F --> C[Change the code]
    C --> P[Test passes]
    P --> N[Run the neighbouring tests]
    N --> W
```

## Kinds of tests

| Kind | Needs | Finds |
|---|---|---|
| `dwmstack`, `dcomp`, `dxgi`, `magnification`, `user32` | QEMU, a LiberNT image or Windows 11 | Differences in what a program sees |
| Emulated card: `neighbours`, `borderless`, `latency` and more | The same | Which monitor flips, when, and to whose picture |
| C host tests | A configured LiberNT tree | Wrong decisions and races, forced in the real files |
| Python host tests | This repository | Wrong rules in single functions |

## Requirements

QEMU 11 with KVM and `vfio-user-pci`, OVMF, Python 3 with Pillow, `socat`, `mkfs.vfat`, GCC and MinGW-w64. Each virtual machine needs 4 GB of memory.

Settings are in [`vm/env.sh`](../vm/env.sh); override them in the environment. They keep the `LDX_` names of LoonieDX, so all three repositories can share one setup.

Build the test runner once:

```bash
. vm/env.sh; mkdir -p "${LDX_TRUN%/*}" "${LDX_TRUN32%/*}"; x86_64-w64-mingw32-gcc -O2 -o "$LDX_TRUN" vm/guest/trun.c && i686-w64-mingw32-gcc -O2 -o "$LDX_TRUN32" vm/guest/trun.c
```

LiberNT builds its API tests for 32 bits only. Some of these tests need 64 bits, because `dwm.exe` or the call itself is 64-bit:

```bash
vm/build-tests64.sh dwmstack /tmp/dwmstack64.exe
```

## On LiberNT

```bash
vm/run-api-tests.sh first LiberNT.iso 300 "/tmp/dwmstack64.exe thumbnail" "/tmp/dwmstack64.exe iconic"
```

With the emulated card, `start` installs the driver and always comes first:

```bash
REGOPTS="DriverOptions=15361 DriverVersion=9728" vm/run-gpu-tests.sh games LiberNT.iso 215 start neighbours borderless latency
```

## On Windows 11

Bring your own Windows 11 and licence. `vm/win11` prepares the reference image, as described in [LoonieDX's VM lab](https://github.com/BDmajora/LoonieDX/blob/main/docs/vm-lab.md). It is never changed afterwards; each run uses a throwaway copy. Put the test programs and a `list.txt` with one test in each line into a folder:

```bash
vm/win11/run-list.sh /tmp/dwm-tests
```

The emulated card on Windows is explained in [LoonieWDDM](https://github.com/BDmajora/LoonieWDDM/blob/main/docs/testing.md). LoonieWDDM also describes the card itself.

## Host tests

```bash
scripts/run-c-host-tests.sh ~/libernt/output-Clang-amd64-debug /tmp/dwm-host-tests composition
```

```bash
python3 scripts/run-python-host-tests.py
```

## Traps

- **An old result looks like a new one.** Delete the result file before a run that may end early.
- **Some rules differ between 32-bit and 64-bit programs on Windows.** Composition surface handles that children inherit are refused only for 32-bit programs.
- **A thread of a hidden desktop cannot read the screen.** Tests that switch desktops must move their threads too.
- **Read the kernel log as well.** An assertion can fire while every check of the test passes.
- **Run only one Windows machine at a time.** The port and the screen are fixed.
- **Direct3D 12 options stop Windows in Direct3D 11 tests.** Use 15361 for Direct3D 11 and 539665 for Direct3D 12.
