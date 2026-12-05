@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>&1 || (echo Open Developer PowerShell for Visual Studio first. & exit /b 1)
where cpack >nul 2>&1 || (echo CPack is required. & exit /b 1)
cmake -S native -B native-portable-build -A x64 -DLJEQ_WINDOWS_EDITOR_PREVIEW=ON -DBUILD_TESTING=OFF
if errorlevel 1 exit /b 1
cmake --build native-portable-build --config Release --target ljeq_editor_preview
if errorlevel 1 exit /b 1
cpack --config native-portable-build\CPackConfig.cmake -C Release -G ZIP -B "%CD%\native-packages"
if errorlevel 1 exit /b 1
echo Portable package created in native-packages.
echo Preview: verify on a clean Windows machine before distributing.
