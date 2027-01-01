@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0"
if not "%~2"=="" exit /b 1
if /i "%~1"=="--verify-only" goto :verify_only
if /i "%~1"=="--sign-private" goto :sign_private
set "LJEQ_BUILD_ONLY="
set "LJEQ_APO_USB="
if /i "%~1"=="--build-only" set "LJEQ_BUILD_ONLY=1"
if /i "%~1"=="--apo-usb" set "LJEQ_APO_USB=1"
if defined LJEQ_APO_USB if not exist "native-packages\apo-usb.json" (
  echo Falta native-packages\apo-usb.json con la revision USB y la devolucion firmada de Microsoft.
  echo El CAB sin firmar y la firma de desarrollo no son instalables. No se hicieron cambios.
  exit /b 1
)
if not "%~1"=="" if not defined LJEQ_BUILD_ONLY if not defined LJEQ_APO_USB (
  echo Usage: Crear-native-installer.cmd [--verify-only ^| --build-only ^| --apo-usb ^| --sign-private]
  exit /b 1
)
where cmake >nul 2>&1 || (echo Open Developer PowerShell for Visual Studio first. & exit /b 1)
where cpack >nul 2>&1 || (echo CPack is required. & exit /b 1)
where ctest >nul 2>&1 || (echo CTest is required. & exit /b 1)
call :ensure_nsis
if errorlevel 1 exit /b 1
echo Close any running LJ-EQ Studio before installing the new version.
cmake -S native -B native-installer-build -A x64 ^
  -DLJEQ_WINDOWS_EDITOR_PREVIEW=ON ^
  -DLJEQ_WINDOWS_INSTALLER_CANDIDATE=ON ^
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
rem Package in a fresh staging directory so an older Setup is never launched.
set "LJEQ_VERSION="
set /p LJEQ_VERSION=<native\VERSION
if not defined LJEQ_VERSION exit /b 1
set "LJEQ_PACKAGE_NAME=LJ-EQ-Studio-%LJEQ_VERSION%-x64-Setup-UNSIGNED.exe"
set "LJEQ_PACKAGE_DIR=%CD%\native-packages"
set "LJEQ_SETUP=%LJEQ_PACKAGE_DIR%\%LJEQ_PACKAGE_NAME%"
set "LJEQ_STAGE=%LJEQ_PACKAGE_DIR%\stage-%RANDOM%-%RANDOM%-%RANDOM%"
mkdir "%LJEQ_STAGE%"
if errorlevel 1 exit /b 1
cpack --config native-installer-build\CPackConfig.cmake -C Release -G NSIS -D "CPACK_NSIS_EXECUTABLE=%LJEQ_MAKENSIS%" -B "%LJEQ_STAGE%"
if errorlevel 1 (
  echo Installer creation failed. Review CPack errors above.
  exit /b 1
)
if not exist "%LJEQ_STAGE%\%LJEQ_PACKAGE_NAME%" (
  echo Expected new Setup was not generated. No installer will be launched.
  exit /b 1
)
for %%I in ("%LJEQ_STAGE%\%LJEQ_PACKAGE_NAME%") do if %%~zI EQU 0 exit /b 1
move /y "%LJEQ_STAGE%\%LJEQ_PACKAGE_NAME%" "%LJEQ_SETUP%" >nul
if errorlevel 1 exit /b 1
if not exist "%LJEQ_SETUP%" exit /b 1
rmdir /s /q "%LJEQ_STAGE%"

echo.
echo Instalador generado en "%CD%\native-packages".
echo Setup: "%LJEQ_SETUP%"
echo Destino predeterminado: "%ProgramFiles%\LJ-EQ Studio".
echo Incluye acceso desde Inicio, acceso directo opcional y desinstalador.
echo Solo incluye LJ-EQ Studio y su DSP. No instala motores ni controladores de terceros.
echo No registra el APO propio ni sustituye motores existentes automaticamente.
echo El instalador no tiene firma digital. Uso personal.
if defined LJEQ_BUILD_ONLY (
  echo Modo build-only: no se abre el instalador.
  exit /b 0
)
if not defined LJEQ_APO_USB goto :studio_check
echo Comprobando firma, hardware y estado previo del par USB de LJ-EQ.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -File "%CD%\native\windows\install-apo-package.ps1" -Plan "%CD%\native-packages\apo-usb.json" -Apply
set "LJEQ_USB_EXIT=%ERRORLEVEL%"
if not "%LJEQ_USB_EXIT%"=="0" (
  echo Instalacion de Studio detenida. Revisa el estado USB anterior. Codigo: %LJEQ_USB_EXIT%.
  exit /b %LJEQ_USB_EXIT%
)
:studio_check
echo.
echo Comprobando el APO de LJ-EQ en la salida actual, sin cambiar dispositivos.
"native-installer-build\Release\ljeq_apo_preflight.exe" --lab-ready --summary
set "LJEQ_AUDIO_CHECK=%ERRORLEVEL%"
if "%LJEQ_AUDIO_CHECK%"=="0" (
  echo La salida admite una prueba aislada. La audicion real sigue pendiente de verificar.
  goto :launch_studio
)
rem Return outside a nested IF block so cmd /c propagates a failed USB check.
if not defined LJEQ_APO_USB goto :studio_only
echo No se confirmo la salida USB despues del registro. Se detiene la instalacion de Studio.
exit /b 1

:studio_only
echo El APO propio no esta confirmado. Studio comprobara la ruta disponible al abrirse.
:launch_studio
echo Abriendo el instalador recien generado. Acepta el aviso UAC y completa la instalacion.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -Command "try { $p = Start-Process -FilePath $env:LJEQ_SETUP -Verb RunAs -Wait -PassThru -ErrorAction Stop; exit $p.ExitCode } catch { Write-Error $_; exit 1 }"
set "LJEQ_SETUP_EXIT=%ERRORLEVEL%"
if not "%LJEQ_SETUP_EXIT%"=="0" (
  echo El instalador no termino correctamente. Codigo: %LJEQ_SETUP_EXIT%.
  exit /b %LJEQ_SETUP_EXIT%
)
echo Instalador finalizado correctamente.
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

:sign_private
rem Signing the pinned private release is opt-in. Never launch Setup here.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Firmar-actualizacion-privada.ps1" -Build
exit /b %errorlevel%

:verify_only
rem Build only test dependencies. No Studio binary, NSIS, CPack or deployment.
where cmake >nul 2>&1 && goto :test_config
set "LJEQ_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%LJEQ_VSWHERE%" exit /b 1
for /f "usebackq delims=" %%V in (`"%LJEQ_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath`) do set "PATH=%%V\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
:test_config
set "LJEQ_QA=native-audit-build\qa104"
cmake -S native -B "%LJEQ_QA%" -A x64 -DBUILD_TESTING=ON ^
  -DLJEQ_WINDOWS_EDITOR_PREVIEW=ON -DLJEQ_WINDOWS_INSTALLER_CANDIDATE=OFF ^
  -DLJEQ_WINDOWS_APO_COM_TRIAL=ON -DLJEQ_WINDOWS_APO_RESIDENT_ENGINE=ON ^
  -DLJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE=ON -DLJEQ_WINDOWS_CONTROL_PIPE_TRIAL=ON ^
  -DLJEQ_WINDOWS_STREAM_TRIAL=ON
if errorlevel 1 exit /b 1
cmake --build "%LJEQ_QA%" --config Release --parallel 4 --target ljeq_regression_tests ljeq_apo_com_trial ljeq_apo_com_smoke ljeq_apo_pcm_smoke ljeq_control_pipe_trial
if errorlevel 1 exit /b 1
ctest --test-dir "%LJEQ_QA%" -C Release --output-on-failure --no-tests=error
exit /b %errorlevel%
