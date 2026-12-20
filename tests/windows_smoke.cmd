@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0windows_smoke.ps1" %*
exit /b %ERRORLEVEL%
