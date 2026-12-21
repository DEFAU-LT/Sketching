@echo off
rem Double-click: builds Interface\Sketching\SketchPage.swf and SketchPanel.swf (MTASC). Log: build-swf.log
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0swf\build-swf.ps1" %*
pause
