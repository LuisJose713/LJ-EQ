# Read-only diagnostic for the exact active Windows render endpoint.
# No elevation, driver installation, registry writes, service restarts or uploads.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'native-installer-build/Release/ljeq_apo_preflight.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw 'Primero compila el candidato con Crear-native-installer.cmd.'
}
$report = & $exe
$code = $LASTEXITCODE
$report | Write-Output
Write-Output "Preflight exit code: $code"
Write-Output 'Comparte el diagnóstico de forma privada si necesitas revisar el INF OEM.'
Write-Output 'No contiene pruebas de audición ni autoriza modificar el controlador.'
