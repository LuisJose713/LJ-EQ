@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0Comprobar-APO-local.ps1"
set "rc=%ERRORLEVEL%"
echo.
echo Resultado del diagnostico: %rc%
pause
exit /b %rc%
