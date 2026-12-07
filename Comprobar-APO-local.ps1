# One-step local QA for the owner. No elevation, installation, signing or endpoint writes.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
        throw 'Abre Developer PowerShell de Visual Studio con CMake instalado.'
    }
    & (Join-Path $PSScriptRoot 'Validar-apo-propio.ps1')
    $exe = Join-Path $PSScriptRoot 'native-apo-local-build\Release\ljeq_apo_preflight.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'No se genero el diagnostico local.' }
    $report = & $exe --lab-ready
    $code = $LASTEXITCODE
    $report | Write-Output
    $folder = Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\Diagnostics'
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
    $path = Join-Path $folder ('APO-' + [DateTime]::Now.ToString('yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N') + '.txt')
    $sha = 'unknown'
    if (Get-Command git -ErrorAction SilentlyContinue) {
        $sha = & git rev-parse HEAD 2>$null
        if ($LASTEXITCODE -ne 0) { $sha = 'unknown' }
    }
    @("Source SHA: $sha", "Preflight exit: $code", $report) | Set-Content -LiteralPath $path -Encoding UTF8
    Write-Output "Informe privado: $path"
    if ($code -ne 0) {
        Write-Warning 'APO nativo no listo para prueba directa. No se altero el audio ni se instalo ningun controlador.'
        exit $code
    }
    Write-Output 'Candidato aislado detectado. Aun falta validar permisos de escritura, procesamiento real y audicion.'
    exit 0
} catch {
    Write-Error $_ -ErrorAction Continue
    exit 2
} finally {
    Pop-Location
}
