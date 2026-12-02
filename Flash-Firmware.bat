@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Flash-Firmware.ps1" %*
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" echo Flash not completed. Check the log above.
pause
exit /b %RC%
