@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build-PC-ASI.ps1"
if errorlevel 1 echo Build failed. See the error above.
pause
