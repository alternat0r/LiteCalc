@echo off
rem Build, test, package and publish a LiteCalc release on GitHub.
rem Options (any order): draft | prerelease | nobump | dryrun   -- see README.md, "Releasing"
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\release.ps1" %*
exit /b %ERRORLEVEL%
