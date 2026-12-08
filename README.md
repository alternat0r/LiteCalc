# LiteCalc — An instant calc.exe

**Goal:** a calculator that opens much faster than the built-in Windows Calculator.
The built-in one is a UWP/XAML app that needs app-package activation. LiteCalc is a single native Win32 exe (~150 KB).
On a test PC it is fully drawn about 52 ms after launch.

<p align="center">
  <img src="docs/screenshots/standard.png" width="240" alt="Standard mode">
  <img src="docs/screenshots/scientific.png" width="240" alt="Scientific mode">
  <img src="docs/screenshots/programmer.png" width="240" alt="Programmer mode">
</p>
<p align="center">
  <img src="docs/screenshots/converter.png" width="240" alt="Unit converter">
  <img src="docs/screenshots/date.png" width="240" alt="Date calculation">
  <img src="docs/screenshots/history.png" width="240" alt="History">
</p>

## Install
In PowerShell (no admin needed):
```powershell
irm https://github.com/alternat0r/LiteCalc/releases/latest/download/install.ps1 | iex
```
The script ([`install.ps1`](install.ps1)):
1. Downloads the latest release from GitHub.
2. Checks its SHA-256 against the release's `SHA256SUMS.txt`, and refuses to install on a mismatch.
3. Installs LiteCalc for your user: Start menu, Win+R `litecalc`, the Calculator key.

Run the same line again to update; settings and history are kept.
Alternatively, download `LiteCalc-<version>-x64.exe` from [Releases](https://github.com/alternat0r/LiteCalc/releases). It runs as a portable app, or run it with `--install`.

Why it is fast:
* No COM, XAML or .NET.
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

The same options are also in the window's system menu (right-click the title bar), along with *About LiteCalc*:

<p align="center"><img src="docs/screenshots/about.png" width="438" alt="About dialog"></p>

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
calc.exe --remove-ms-calculator   remove Microsoft Calculator (Store app) for this user and move leftover
                                  shortcuts to it (Start menu, desktop) to the Recycle Bin, asks first
calc.exe --restore-ms-calculator  open its Microsoft Store page to reinstall it
(add --quiet to skip prompts)
```
**Updating:** run `--install` from a newer `calc.exe` (or use *Update installed LiteCalc* in the title-bar menu) and the installed copy is updated in place:
* The installed exe is replaced even while it is running: the old file is renamed aside, then the new one is copied in.
* Open LiteCalc windows are closed gracefully and reopened on the new version at the same position.
* Settings, history, the Start menu shortcut and the default-calculator setting are kept.
* Installing the **same** version just refreshes the installation.
* This works even when LiteCalc is the default calculator. That redirect catches every file named `calc.exe`, but LiteCalc passes any `calc.exe` outside the Windows folder through to the real file, so running a newer `calc.exe --install` still updates.
* Installing an **older** version asks first. With `--quiet` it is refused (exit code 2) unless you add `--force`.

**Default calculator:** Windows has no setting for a default calculator, so LiteCalc uses two mechanisms:
* The per-user Calculator-key mapping.
* With admin, an *Image File Execution Options* redirect for `calc.exe`. This makes `calc.exe`, Win+R `calc` and shortcuts to it open LiteCalc.
  The redirect points at a copy in `C:\Program Files\LiteCalc`, which only administrators can change, not at the per-user install. The redirect is machine-wide and also fires when an elevated program starts `calc.exe`. If it pointed at a file your normal account can modify, malware running as you could swap it and gain admin rights. `--install` keeps that copy up to date (asking for admin if needed), and `--unset-default` removes it. That copy shares the installed copy's settings and history.

The installed copy is named `LiteCalc.exe` precisely so that this redirect cannot loop.

**Start menu search:** typing "calculator" in Start finds Microsoft's Calculator *Store app*. Windows opens that app through its app package, not through `calc.exe`, so the redirect above cannot catch it. LiteCalc's Start shortcut is therefore named **LiteCalc Calculator**, so the same search also lists LiteCalc. Windows ranks results by how often you open them, so after you pick LiteCalc a few times it moves to the top. To get rid of the Microsoft app entirely, run `LiteCalc.exe --remove-ms-calculator` (or uninstall it from Settings → Apps). It is removed for your user only, with no admin needed. Any leftover shortcut to it (for example one dragged into the Start Menu folder) would keep a dead "Calculator" entry in Start, so those are moved to the Recycle Bin as well; `--restore-ms-calculator` opens its Store page to get it back.

Windows ignores registry redirects (IFEO) for Store apps, so `CalculatorApp.exe` cannot be redirected the way `calc.exe` is.

## Security hardening
| Protection | What it does |
|---|---|
| **No DLL planting** | Windows loads every DLL LiteCalc uses from System32 only, never from the exe's own folder. A fake `uxtheme.dll`, `dwmapi.dll` or `version.dll` placed next to a portable `calc.exe` (e.g. in Downloads) is ignored. Static imports are covered by the `/DEPENDENTLOADFLAG:0x800` linker option, later loads by `SetDefaultDllDirectories` |
| **Image-load policy** | No DLLs from network shares or low-integrity locations; System32 copies are preferred |
| **No legacy injection points** | AppInit_DLLs, global window-hook DLLs, legacy IMEs and Winsock LSPs are blocked from loading into LiteCalc |
| **Control Flow Guard, CET shadow stack, stack cookies (`/GS`)** | Block common memory-corruption exploits |
| **ASLR (high entropy), DEP** | Unpredictable memory layout; data cannot be executed |
| **Admin-only default-calculator target** | See *Default calculator* above |

Not included: code signing, which needs a paid certificate (`release.bat` is the place to add it), and anti-debug or anti-tamper checks. Anything running with admin rights can bypass those, so they are not worth it for a calculator.
Measured cost of all of the above: about 6 KB of exe size and no measurable startup time.

## Requirements
* **Windows 10 version 1607 (Anniversary Update, build 14393) or later**, including Windows 11. Any edition works: Home, Pro, Enterprise, Education, LTSB/LTSC 2016+, and Windows Server 2016+.
  The per-monitor DPI functions LiteCalc uses (`GetDpiForWindow` and others) first appeared in 1607, so on Windows 7, 8.1 or older Windows 10 builds the exe will not start.
* Nothing to install: the Universal C Runtime is part of Windows 10/11.
* Some visual touches need newer builds but simply turn off on older ones:
  * The dark title bar needs Windows 10 version 2004 or later.
  * Sharp scaling across monitors with different DPI needs 1703 or later.
* 64-bit Windows uses the x64 build (default). Use `build.bat x86` for 32-bit Windows 10 and `build.bat arm64` for ARM PCs.

## Build
`build.bat` (x64; `x86` / `arm64` optional) → `build\calc.exe`, or open `calc.sln` (Release | x64).
Tests: `build.bat test` builds and runs `tests\test_engine.cpp`.

## Releasing
`release.bat` publishes a GitHub release to https://github.com/alternat0r/LiteCalc. It needs the [GitHub CLI](https://cli.github.com/) logged in (`gh auth login`).

Each release:
1. Checks that the working tree is clean and in sync with GitHub.
2. Builds, which bumps the minor version.
3. Runs the engine tests. A failure stops the release.
4. Packages `LiteCalc-<version>-x64.zip`, a standalone `LiteCalc-<version>-x64.exe` and `SHA256SUMS.txt`.
5. Writes release notes from the commits since the previous release.
6. Commits the version bump, tags `v<version>`, pushes, and creates the GitHub release.

| Option | Effect |
|---|---|
| `release.bat draft` | Create the release as a draft (review it on GitHub, then publish) |
| `release.bat prerelease` | Mark the release as a pre-release |
| `release.bat nobump` | Release the current version without bumping it |
| `release.bat dryrun` | Build, test and package into `dist\` only. Nothing is committed, tagged or pushed |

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
