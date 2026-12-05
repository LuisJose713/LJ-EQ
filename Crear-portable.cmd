@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Crear-portable.ps1"
set "RESULT=%ERRORLEVEL%"
echo.
if not "%RESULT%"=="0" echo No se completo la generacion. Revise el mensaje anterior.
pause
exit /b %RESULT%
