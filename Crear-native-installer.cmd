@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>&1 || (echo Open Developer PowerShell for Visual Studio first. & exit /b 1)
where cpack >nul 2>&1 || (echo CPack is required. & exit /b 1)
where ctest >nul 2>&1 || (echo CTest is required. & exit /b 1)
cmake -S native -B native-installer-build -A x64 -DLJEQ_WINDOWS_EDITOR_PREVIEW=ON -DLJEQ_WINDOWS_INSTALLER_CANDIDATE=ON -DBUILD_TESTING=ON -DLJEQ_WINDOWS_APO_COM_TRIAL=OFF -DLJEQ_WINDOWS_CONTROL_PIPE_TRIAL=OFF -DLJEQ_WINDOWS_APO_ADAPTER=OFF -DLJEQ_WINDOWS_APO_RESIDENT_ENGINE=OFF -DLJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE=OFF -DLJEQ_WINDOWS_PROBE=OFF -DLJEQ_WINDOWS_STREAM_TRIAL=OFF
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
echo Unsigned QA Studio installer created in native-packages.
echo External Equalizer APO route only. No experimental APO, WDK or Inf2Cat required.
echo Verify profiles and audio on a real PC before release.
