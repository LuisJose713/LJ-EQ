@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>&1 || (echo Open Developer PowerShell for Visual Studio first. & exit /b 1)
cmake -S native -B native-verified-build -A x64 -DLJEQ_WINDOWS_EDITOR_PREVIEW=ON -DLJEQ_WINDOWS_INSTALLER_CANDIDATE=OFF -DLJEQ_WINDOWS_APO_COM_TRIAL=OFF -DLJEQ_WINDOWS_CONTROL_PIPE_TRIAL=OFF -DLJEQ_WINDOWS_APO_ADAPTER=OFF -DLJEQ_WINDOWS_APO_RESIDENT_ENGINE=OFF -DLJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE=OFF -DLJEQ_WINDOWS_PROBE=OFF -DLJEQ_WINDOWS_STREAM_TRIAL=OFF -DBUILD_TESTING=ON
if errorlevel 1 exit /b 1
cmake --build native-verified-build --config Release --parallel
if errorlevel 1 exit /b 1
ctest --test-dir native-verified-build -C Release --output-on-failure --no-tests=error
if errorlevel 1 exit /b 1
cpack --config native-verified-build\CPackConfig.cmake -C Release -G ZIP -B "%CD%\native-packages"
if errorlevel 1 exit /b 1
echo Build and automated tests passed. Portable ZIP created in native-packages.
echo Physical WASAPI, visual stress, and clean-machine tests remain manual.
