@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0dev.ps1" -NoBuild -AppArgs "--open-settings"
if errorlevel 1 pause
