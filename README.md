# LiteCalc — a calc.exe that opens instantly

**Goal:** a calculator that opens much faster than the built-in Windows Calculator.
The built-in one is a UWP/XAML app that needs app-package activation. LiteCalc is a single native Win32 exe (~115 KB) built with Visual C++ 2022.
On a test PC it was ready in about 70–100 ms, and that figure includes the launcher's own overhead.

Why it is fast:
* The keypad is painted with GDI instead of being ~40 child windows.
* Converter and Date controls are only created when first opened.
* Static VC runtime plus the Universal CRT that ships with Windows 10/11 (no redistributable).
* Windows' ~140 ms open animation is turned off for LiteCalc's window.
* `shell32`/`ole32` are delay-loaded, because only install/uninstall uses them.
* The IME / Text Services Framework is disabled for the process (`ImmDisableIME`). A calculator never needs CJK text composition, and the first focus would otherwise load ~10 extra DLLs. This takes first paint from ~74 ms to ~52 ms.
* Small icon sizes are stored as plain bitmaps, so showing the app icon never loads Windows' image-codec DLLs.

### Measuring startup
`build.bat timing` builds `build\calc_timing.exe`, which logs ms from process creation to `wWinMain` and to the end of the first paint.
`powershell -File tools\measure_startup.ps1` launches it 25 times and prints the medians.
* No COM, XAML or .NET.

## Features
| | |
|---|---|
| **Standard** | Expression entry with correct precedence, live `= result` preview, %, 1/x, x², √x, ±, memory |
| **Scientific** | trig (+ `2nd` inverse, `hyp`), DEG/RAD/GRAD, ln, log, eˣ, 10ˣ, xʸ, √, ∛, n!, mod, \|x\|, π, e, EXP, Ans, Rand |
| **Programmer** | 64-bit, live HEX/DEC/OCT/BIN, AND/OR/XOR/NOT, shifts, mod |
| **Converter** | 12 categories: length, mass, temperature, area, volume, speed, time, data, pressure, energy, power, angle |
| **Date** | Difference between dates, add/subtract days |
| **Mini mode** | Toolbar button or Alt+Up (Alt+Down to return): small Standard calculator that stays on top |
| **History** | Toolbar button or Ctrl+H. Kept across sessions, modes and windows; click an entry to restore it |
| **Always on top** | Pin button or Ctrl+T |
| **Drag anywhere** | Press on any part of the window (keys, display, tabs, history, empty space) and move the mouse to drag the window. A press without moving is still a normal click. Text boxes and dropdowns keep their normal behaviour. |
| **No open animation** | By default the window appears instantly. Windows' fade/zoom (open, close, minimize, maximize) is turned off for LiteCalc only. Turn it back on with *Window animations* in the title-bar menu |
| **Multiple windows** | New-window button or Ctrl+N. Every window shares the same history. Ctrl+W closes the current window |

The same options are also in the window's system menu (right-click the title bar).

Data is portable: `calc.ini` and `calc-history.txt` live next to the exe. If that folder is read-only, they go to `%LOCALAPPDATA%\LiteCalc`.

## Command line
```
calc.exe --install            install for this user: %LOCALAPPDATA%\Programs\LiteCalc\LiteCalc.exe,
                              Start menu shortcut, Win+R "litecalc", Calculator keyboard key, Apps & features entry
calc.exe --install --default  install and also make it the default calculator
calc.exe --set-default        make LiteCalc the system default calculator (asks for admin)
calc.exe --unset-default      restore Windows Calculator
calc.exe --uninstall          remove everything that --install created
calc.exe --version            show the version
(add --quiet to skip prompts)
```
**Updating:** run `--install` from a newer `calc.exe` (or use *Update installed LiteCalc* in the title-bar menu) and the installed copy is updated in place:
* The installed exe is replaced even while it is running: the old file is renamed aside, then the new one is copied in.
* Open LiteCalc windows are closed gracefully and reopened on the new version at the same position.
* Settings, history, the Start menu shortcut and the default-calculator setting are kept.
* Installing the **same** version just refreshes the installation.
* Installing an **older** version asks first. With `--quiet` it is refused (exit code 2) unless you add `--force`.

**Default calculator:** Windows has no setting for a default calculator, so LiteCalc uses two mechanisms:
* The per-user Calculator-key mapping.
* With admin, an *Image File Execution Options* redirect for `calc.exe`. This makes `calc.exe`, Win+R `calc` and shortcuts to it open LiteCalc.

The installed copy is named `LiteCalc.exe` precisely so that this redirect cannot loop. The Calculator *Store app tile* in the Start menu still opens the Microsoft app.

## Build
`build.bat` (x64; `x86` / `arm64` optional) → `build\calc.exe`, or open `calc.sln` (Release | x64).
Tests: `tests\test_engine.cpp`.

## Versioning
The version (`MAJOR.MINOR.PATCH`) is kept in one place: `src/version.h`.
**Every build increments the minor version automatically**:
* `build.bat` runs `tools\bump_version.ps1` before compiling.
* `calc.vcxproj` runs it as a pre-build event, so building in Visual Studio counts too.

The version appears in:
* The exe's file properties (Details tab).
* The Apps & features entry.
* `calc.exe --version` and `--help`.
* *About LiteCalc* in the title-bar menu.

| Want to… | Run |
|---|---|
| Rebuild without changing the version | `build.bat nobump` |
| Start a new major version (x+1.0.0) | `powershell -File tools\bump_version.ps1 -Part major` |
| Bump only the patch number | `powershell -File tools\bump_version.ps1 -Part patch` |
