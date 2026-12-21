@echo off
rem Double-click after build.cmd: packs build\Sketching-<version>.zip (run build.cmd and build-swf.cmd first).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\package.ps1" %1
pause
