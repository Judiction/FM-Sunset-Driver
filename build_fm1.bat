@echo off
rem FM1 Sunset Driver - builds the FM-1 firmware package (firmware\*.fwsc) in WSL's Ubuntu-24.04.
rem The first run installs the tools and the toolchain there (a few hundred MB); later runs take a minute.
wsl -d Ubuntu-24.04 -u root --cd "%~dp0." -- sh tools/build_fm1.sh %*
pause
