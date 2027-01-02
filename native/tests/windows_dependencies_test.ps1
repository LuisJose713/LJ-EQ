# Offline regression shared with the portable test suite. No drivers are run.
$ErrorActionPreference = 'Stop'
& cmake -P (Join-Path $PSScriptRoot 'native_only.cmake')
if ($LASTEXITCODE -ne 0) { throw 'Native Studio dependency check failed' }
Write-Output 'OK: native-only audio installation policy'
& (Join-Path $PSScriptRoot 'windows_usb_install_test.ps1')
