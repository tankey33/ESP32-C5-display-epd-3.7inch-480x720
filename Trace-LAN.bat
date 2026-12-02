@echo off
setlocal
cd /d "%~dp0"
set "PY=C:\Espressif\python_env\idf5.5_py3.14_env\Scripts\python.exe"
if not exist "%PY%" (
  echo Python environment not found: %PY%
  pause
  exit /b 1
)
"%PY%" "%~dp0tools\lan_trace.py" %*
set "RC=%ERRORLEVEL%"
echo Capture exit code: %RC%
pause
exit /b %RC%
