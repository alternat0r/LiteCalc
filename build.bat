@echo off
rem Builds a small, portable calc.exe.
rem Hardening: /GS stack checks, /guard:cf Control Flow Guard, /CETCOMPAT shadow stack,
rem /DEPENDENTLOADFLAG:0x800 = load statically imported DLLs from System32 only (no DLL planting).
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`call "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR ( echo Visual Studio with the C++ build tools was not found. & exit /b 1 )

rem Options (any order): x86 | arm64 | nobump | timing | test
rem   test   = build and run the engine unit tests only (build\test_engine.exe)
rem   timing = profiling build (build\calc_timing.exe, no version bump); measure with tools\measure_startup.ps1
set ARCH=x64
set BUMP=1
set EXTRA=
set OUT=calc
set TEST=0
for %%A in (%*) do (
  if /i "%%A"=="x86" set ARCH=x86
  if /i "%%A"=="arm64" set ARCH=x64_arm64
  if /i "%%A"=="nobump" set BUMP=0
  if /i "%%A"=="test" set TEST=1
  if /i "%%A"=="timing" ( set BUMP=0& set EXTRA=/DLC_TIMING& set OUT=calc_timing)
)
call "%VSDIR%\VC\Auxiliary\Build\vcvarsall.bat" %ARCH% >nul 2>nul || exit /b 1

cd /d "%~dp0"
if not exist build mkdir build

if "%TEST%"=="1" (
  cl /nologo /utf-8 /std:c++17 /O1 /MT /DUNICODE /D_UNICODE /Fobuild\ /Febuild\test_engine.exe tests\test_engine.cpp /link /SUBSYSTEM:CONSOLE >build\test_build.log || ( type build\test_build.log & exit /b 1 )
  del build\test_engine.obj 2>nul
  build\test_engine.exe
  exit /b %ERRORLEVEL%
)

rem Auto-increment the minor version on every build
if "%BUMP%"=="1" powershell -NoProfile -ExecutionPolicy Bypass -File tools\bump_version.ps1 || exit /b 1

rc /nologo /fo build\calc.res src\calc.rc || exit /b 1
cl /nologo /utf-8 /std:c++17 /O1 /Os /GS /guard:cf /Gy /Gw /GL /GR- /EHs-c- /MT /W4 /wd4100 /DUNICODE /D_UNICODE %EXTRA% ^
   /Fobuild\ /Febuild\%OUT%.exe src\calc.cpp build\calc.res ^
   /link /NODEFAULTLIB:libucrt.lib ucrt.lib /DELAYLOAD:shell32.dll /DELAYLOAD:ole32.dll /DELAYLOAD:version.dll /DELAYLOAD:comctl32.dll /SUBSYSTEM:WINDOWS /guard:cf /CETCOMPAT /DEPENDENTLOADFLAG:0x800 /OPT:REF /OPT:ICF /LTCG /MANIFEST:NO /DEBUG:NONE /EMITPOGOPHASEINFO /Brepro || exit /b 1

del build\calc.obj 2>nul
for %%F in (build\%OUT%.exe) do echo Built %%~fF  (%%~zF bytes)
