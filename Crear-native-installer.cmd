@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>&1 || (echo Open Developer PowerShell for Visual Studio first. & exit /b 1)
where cpack >nul 2>&1 || (echo CPack is required. & exit /b 1)
where ctest >nul 2>&1 || (echo CTest is required. & exit /b 1)
echo Close any running LJ-EQ Studio before installing the new version.
cmake -S native -B native-installer-build -A x64 ^
  -DLJEQ_WINDOWS_EDITOR_PREVIEW=ON ^
  -DLJEQ_WINDOWS_INSTALLER_CANDIDATE=ON ^
  -DLJEQ_WINDOWS_INSTALLER_OFFER_EXTERNAL_APO=ON ^
  -DBUILD_TESTING=ON ^
  -DLJEQ_WINDOWS_APO_COM_TRIAL=OFF ^
  -DLJEQ_WINDOWS_CONTROL_PIPE_TRIAL=OFF ^
  -DLJEQ_WINDOWS_APO_ADAPTER=OFF ^
  -DLJEQ_WINDOWS_APO_RESIDENT_ENGINE=OFF ^
  -DLJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE=OFF ^
  -DLJEQ_WINDOWS_PROBE=OFF ^
  -DLJEQ_WINDOWS_STREAM_TRIAL=OFF
if errorlevel 1 exit /b 1
cmake --build native-installer-build --config Release --parallel
if errorlevel 1 exit /b 1
ctest --test-dir native-installer-build -C Release --output-on-failure --no-tests=error
if errorlevel 1 exit /b 1
cpack --config native-installer-build\CPackConfig.cmake -C Release -G NSIS -B "%CD%\native-packages"
if errorlevel 1 (
  echo Installer creation failed. Install NSIS from its official project and retry.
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
