@echo off
rem Double-click this to rebuild the browser simulator (docs\index.html).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build_sim.ps1"
pause
