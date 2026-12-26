# One-step local QA for the owner. No elevation, installation, signing or endpoint writes.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
function Get-ReviewedRevision {
    $revision = (& git -C $PSScriptRoot rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $revision -notmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') {
        throw 'No se pudo identificar la revision exacta.'
    }
    $changes = @(& git -C $PSScriptRoot status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'El codigo versionado tiene cambios locales.' }
    return $revision
}
function Get-LocalApoEvidence([string]$BuildDirectory) {
    $pins = @{}
    foreach ($name in @('ljeq_apo_preflight.exe','ljeq_apo_com_trial.dll','ljeq_apo_com_trial.pdb')) {
        $item = Get-Item -LiteralPath (Join-Path $BuildDirectory $name)
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.Length -le 0) {
            throw "Artefacto invalido: $name"
        }
        $pins[$name] = (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash
    }
    return $pins
}
function Assert-LocalApoEvidence([hashtable]$Before,[hashtable]$After) {
    $names = @('ljeq_apo_preflight.exe','ljeq_apo_com_trial.dll','ljeq_apo_com_trial.pdb')
    if ($Before.Count -ne $names.Count -or $After.Count -ne $names.Count) {
        throw 'Evidencia de compilacion incompleta.'
    }
    foreach ($name in $names) {
        if (-not $Before.ContainsKey($name) -or -not $After.ContainsKey($name) -or
            $Before[$name] -notmatch '^[0-9A-Fa-f]{64}$' -or $Before[$name] -ine $After[$name]) {
            throw "Artefacto cambiado durante el diagnostico: $name"
        }
    }
}
Push-Location -LiteralPath $PSScriptRoot
try {
    if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
        throw 'Abre Developer PowerShell de Visual Studio con CMake instalado.'
    }
    $sha = Get-ReviewedRevision
    & (Join-Path $PSScriptRoot 'Validar-apo-propio.ps1')
    if ((Get-ReviewedRevision) -cne $sha) { throw 'La revision cambio durante las pruebas.' }
    $build = Join-Path $PSScriptRoot 'native-apo-local-build\Release'
    $pins = Get-LocalApoEvidence $build
    $exe = Join-Path $build 'ljeq_apo_preflight.exe'
    $report = & $exe --lab-ready
    $code = $LASTEXITCODE
    if ($code -notin @(0,1,2,3,4,5,6)) { throw "Salida inesperada del diagnostico: $code" }
    if ((Get-ReviewedRevision) -cne $sha) { throw 'La revision cambio durante el diagnostico.' }
    Assert-LocalApoEvidence $pins (Get-LocalApoEvidence $build)
    $report | Write-Output
    $folder = Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\Diagnostics'
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
    $path = Join-Path $folder ('APO-' + [DateTime]::Now.ToString('yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N') + '.txt')
    $lines = @('PRIVATE LOCAL QA - NOT DEPLOYMENT APPROVAL',
        "Source SHA: $sha",
        "Captured UTC: $([DateTime]::UtcNow.ToString('o'))",
        "Windows version: $([Environment]::OSVersion.Version)",
        'Standalone COM/PCM tests: passed',
        "Preflight exit: $code")
    foreach ($name in ($pins.Keys | Sort-Object)) { $lines += "SHA256 $name : $($pins[$name])" }
    $lines += 'No actual protected-audio loading or physical playback proven.'
    $lines += $report
    $lines | Set-Content -LiteralPath $path -Encoding UTF8
    Write-Output "Informe privado: $path"
    if ($code -ne 0) {
        Write-Warning 'APO nativo no listo para prueba directa. No se altero el audio ni se instalo ningun controlador.'
        exit $code
    }
    Write-Output 'Se pudo abrir el perfil para editarlo sin guardar cambios. Falta verificar la persistencia y el procesamiento de audio real.'
    exit 0
} catch {
    Write-Error $_ -ErrorAction Continue
    exit 2
} finally {
    Pop-Location
}
