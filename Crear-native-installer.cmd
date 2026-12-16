@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>&1 || (echo Open Developer PowerShell for Visual Studio first. & exit /b 1)
where cpack >nul 2>&1 || (echo CPack is required. & exit /b 1)
where ctest >nul 2>&1 || (echo CTest is required. & exit /b 1)
call :ensure_nsis
if errorlevel 1 exit /b 1
echo Close any running LJ-EQ Studio before installing the new version.
cmake -S native -B native-installer-build -A x64 ^
  -DLJEQ_WINDOWS_EDITOR_PREVIEW=ON ^
  -DLJEQ_WINDOWS_INSTALLER_CANDIDATE=ON ^
  -DLJEQ_WINDOWS_INSTALLER_OFFER_EXTERNAL_APO=ON ^
  -DBUILD_TESTING=ON ^
  -DLJEQ_WINDOWS_APO_COM_TRIAL=ON ^
  -DLJEQ_WINDOWS_CONTROL_PIPE_TRIAL=OFF ^
  -DLJEQ_WINDOWS_APO_ADAPTER=OFF ^
  -DLJEQ_WINDOWS_APO_RESIDENT_ENGINE=ON ^
  -DLJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE=ON ^
  -DLJEQ_WINDOWS_PROBE=OFF ^
  -DLJEQ_WINDOWS_STREAM_TRIAL=OFF
if errorlevel 1 exit /b 1
cmake --build native-installer-build --config Release --parallel
if errorlevel 1 exit /b 1
ctest --test-dir native-installer-build -C Release --output-on-failure --no-tests=error
if errorlevel 1 exit /b 1
cpack --config native-installer-build\CPackConfig.cmake -C Release -G NSIS -D "CPACK_NSIS_EXECUTABLE=%LJEQ_MAKENSIS%" -B "%CD%\native-packages"
if errorlevel 1 (
  echo Installer creation failed. Review CPack errors above.
  exit /b 1
)
echo.
echo Instalador generado en "%CD%\native-packages".
echo Ejecuta LJ-EQ-Studio-*-x64-Setup-UNSIGNED.exe y acepta el aviso UAC.
echo Destino predeterminado: "%ProgramFiles%\LJ-EQ Studio".
echo Incluye acceso desde Inicio, acceso directo opcional y desinstalador.
echo Ofrece instalar Equalizer APO si falta; requiere confirmacion del usuario.
echo No registra el APO propio ni sustituye motores existentes automaticamente.
echo El instalador no tiene firma digital. Verifica en Windows antes de distribuir.
echo APO propio compilado y pruebas locales completadas en native-installer-build\Release.
echo El DLL experimental NO se instala ni registra en salidas fisicas.
exit /b 0

:ensure_nsis
call :find_nsis
if defined LJEQ_MAKENSIS goto :nsis_ready
echo NSIS not found. Installing build dependency through Windows Package Manager...
where winget.exe >nul 2>&1
if errorlevel 1 (
  echo WinGet is not available. Install or enable Microsoft App Installer and retry.
  exit /b 1
)
winget install --id NSIS.NSIS --exact --source winget --silent --accept-package-agreements --accept-source-agreements
set "LJEQ_WINGET_EXIT=%ERRORLEVEL%"
rem The current shell does not inherit PATH updates from an installer.
call :find_nsis
if not defined LJEQ_MAKENSIS (
  echo NSIS is not usable after WinGet. WinGet exit code: %LJEQ_WINGET_EXIT%.
  echo Check network access, package manager policy and administrator authorization.
  exit /b 1
)
:nsis_ready
for %%I in ("%LJEQ_MAKENSIS%") do set "LJEQ_NSIS_DIR=%%~dpI"
set "PATH=%LJEQ_NSIS_DIR%;%PATH%"
echo NSIS compiler: "%LJEQ_MAKENSIS%"
"%LJEQ_MAKENSIS%" /VERSION
if errorlevel 1 exit /b 1
echo.
exit /b 0

:find_nsis
set "LJEQ_MAKENSIS="
rem Standard installs and both registry views work even before PATH refresh.
for %%D in ("%ProgramFiles(x86)%\NSIS" "%ProgramFiles%\NSIS") do call :check_nsis "%%~D\makensis.exe"
if defined LJEQ_MAKENSIS exit /b 0
for %%V in (32 64) do (
  for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\NSIS" /ve /reg:%%V 2^>nul') do (
    if /i "%%A"=="REG_SZ" call :check_nsis "%%B\makensis.exe"
  )
)
if defined LJEQ_MAKENSIS exit /b 0
for /f "delims=" %%I in ('where $PATH:makensis.exe 2^>nul') do call :check_nsis "%%I"
exit /b 0

:check_nsis
if defined LJEQ_MAKENSIS exit /b 0
if not exist "%~1" exit /b 0
"%~1" /VERSION >nul 2>&1
if not errorlevel 1 set "LJEQ_MAKENSIS=%~f1"
exit /b 0
