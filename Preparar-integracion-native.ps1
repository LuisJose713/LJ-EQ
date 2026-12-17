# REVIEW ONLY: collect exact active render-device evidence and stage an
# unsigned component if trusted WDK tools are installed. No device writes.
[CmdletBinding()]
param([switch]$ValidateFirst)
$ErrorActionPreference = 'Stop'
$testedSource = $null
if ($ValidateFirst) {
    $testedSource = (& git -C $PSScriptRoot rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $testedSource -notmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') { throw 'No se pudo identificar el commit.' }
    $changes = @(& git -C $PSScriptRoot status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'La revision requiere archivos versionados sin cambios locales.' }
    & (Join-Path $PSScriptRoot 'Validar-apo-propio.ps1')
    $build = Join-Path $PSScriptRoot 'native-apo-local-build\Release'
} else {
    $build = Join-Path $PSScriptRoot 'native-installer-build\Release'
}
$preflight = Join-Path $build 'ljeq_apo_preflight.exe'
$dll = Join-Path $build 'ljeq_apo_com_trial.dll'
foreach ($file in @($preflight,$dll)) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw 'Primero ejecuta Crear-native-installer.cmd.'
    }
}
$testedHashes = @{}
if ($ValidateFirst) {
    foreach ($file in @($preflight,$dll)) {
        $testedHashes[$file] = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
    }
}
function Assert-ReviewInputs {
    if (-not $ValidateFirst) { return }
    $actual = (& git -C $PSScriptRoot rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $actual -cne $testedSource) { throw 'El commit cambio durante la validacion.' }
    $changes = @(& git -C $PSScriptRoot status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'El codigo versionado cambio durante la validacion.' }
    foreach ($file in @($preflight,$dll)) {
        if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ine $testedHashes[$file]) { throw 'Un binario cambio durante la revision.' }
    }
}
Assert-ReviewInputs
function Read-Preflight {
    $lines = @(& $preflight)
    $code = $LASTEXITCODE
    if ($code -eq 5) { throw 'Cambio la salida o el formato durante la revision. Repite con la salida fija.' }
    if ($code -notin @(0,3,4)) { throw "Preflight no utilizable (exit $code)." }
    $ids = @($lines | ForEach-Object {
        if ($_ -match '^Endpoint: (\{0\.0\.0\.00000000\}\.\{[0-9A-Fa-f-]{36}\})$') { $Matches[1] }
    })
    if ($ids.Count -ne 1) { throw 'No se pudo verificar la salida.' }
    [pscustomobject]@{ Endpoint = $ids[0]; Code = $code; Lines = $lines }
}
function Read-DeviceValue([string]$Id,[string]$Key) {
    (Get-PnpDeviceProperty -InstanceId $Id -KeyName $Key -ErrorAction Stop).Data
}
function Resolve-Media([string]$Endpoint) {
    $id = 'SWD\MMDEVAPI\' + $Endpoint
    $seen = @{}
    for ($depth = 0; $depth -lt 8; $depth++) {
        if (-not $id -or $seen.ContainsKey($id)) { throw 'Jerarquia PnP ambigua.' }
        $seen[$id] = $true
        $found = @(Get-PnpDevice -PresentOnly -InstanceId $id | Where-Object { $_.InstanceId -ieq $id })
        if ($found.Count -ne 1) { throw 'No se pudo verificar el devnode exacto.' }
        $class = [guid](Read-DeviceValue $id 'DEVPKEY_Device_ClassGuid')
        if ($class -eq [guid]'4d36e96c-e325-11ce-bfc1-08002be10318') {
            $hardware = @(Read-DeviceValue $id 'DEVPKEY_Device_HardwareIds')
            if (-not $hardware.Count -or $hardware.Count -gt 64) { throw 'Hardware IDs no verificables.' }
            $inf = [string](Read-DeviceValue $id 'DEVPKEY_Device_DriverInfPath')
            if ($inf -notmatch '^[A-Za-z0-9_.-]+\.inf$') { throw 'Nombre INF no valido.' }
            return [pscustomobject]@{
                InstanceId = $id
                HardwareIds = $hardware
                Inf = $inf
                InfSection = [string](Read-DeviceValue $id 'DEVPKEY_Device_DriverInfSection')
                DriverVersion = [string](Read-DeviceValue $id 'DEVPKEY_Device_DriverVersion')
                Provider = [string](Read-DeviceValue $id 'DEVPKEY_Device_DriverProvider')
            }
        }
        $id = [string](Read-DeviceValue $id 'DEVPKEY_Device_Parent')
    }
    throw 'No se encontro ancestro MEDIA verificable.'
}
function Find-MicrosoftTool([string]$Name) {
    $kits = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Windows Kits\10'
    $roots = @((Join-Path $kits 'bin'),(Join-Path $kits 'tools')) | Where-Object { Test-Path -LiteralPath $_ -PathType Container }
    if (-not $roots) { return $null }
    foreach ($item in @(Get-ChildItem -LiteralPath $roots -Recurse -File -Filter $Name -ErrorAction SilentlyContinue |
            Where-Object { $_.Directory.Name -in @('x64','x86') } | Sort-Object FullName -Descending)) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
        $sig = Get-AuthenticodeSignature -LiteralPath $item.FullName
        if ($sig.Status -eq 'Valid' -and $sig.SignerCertificate.Subject -match '(?:^|,\s*)O=Microsoft Corporation(?:,|$)') {
            return $item.FullName
        }
    }
    return $null
}
function Copy-ReviewInf([string]$Name,[string]$Destination) {
    if ($Name -notmatch '^[A-Za-z0-9_.-]+\.inf$') { throw 'INF no valido.' }
    $item = Get-Item -LiteralPath (Join-Path (Join-Path $env:windir 'INF') $Name)
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -le 0 -or $item.Length -gt 8MB) { throw 'INF fuera del limite de revision.' }
    Copy-Item -LiteralPath $item.FullName -Destination (Join-Path $Destination $Name)
}
$first = Read-Preflight
$media = Resolve-Media $first.Endpoint
$root = New-Item -ItemType Directory -Path (Join-Path $env:LOCALAPPDATA ('LJ-EQ Studio\IntegrationReview\' + [guid]::NewGuid().ToString('N'))) -Force
$infDir = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'inf-review')
$first.Lines | Set-Content -LiteralPath (Join-Path $root.FullName 'preflight.txt') -Encoding UTF8
$media | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $root.FullName 'media.json') -Encoding UTF8
Copy-ReviewInf $media.Inf $infDir.FullName
$pnp = Join-Path $env:windir 'System32\pnputil.exe'
$driverRows = @(& $pnp /enum-devices /instanceid $media.InstanceId /drivers 2>&1)
$driverCode = $LASTEXITCODE
$driverRows | Out-File -LiteralPath (Join-Path $root.FullName 'matching-drivers.txt') -Encoding UTF8
$interfaceRows = @(& $pnp /enum-devices /instanceid $media.InstanceId /interfaces 2>&1)
$interfaceCode = $LASTEXITCODE
$interfaceRows | Out-File -LiteralPath (Join-Path $root.FullName 'interfaces.txt') -Encoding UTF8
# Names from localized pnputil output are evidence only.
$names = @($driverRows | ForEach-Object {
    [regex]::Matches([string]$_,'(?i)\boem[0-9]+\.inf\b') | ForEach-Object { $_.Value.ToLowerInvariant() }
} | Sort-Object -Unique)
$infComplete = $true
if ($names.Count -gt 64) { $infComplete = $false }
else {
    foreach ($name in $names) {
        if ($name -ieq $media.Inf) { continue }
        try { Copy-ReviewInf $name $infDir.FullName }
        catch { $infComplete = $false; Write-Warning "No se pudo copiar $name para revision." }
    }
}
$after = Read-Preflight
$recheck = Resolve-Media $after.Endpoint
if ($first.Endpoint -cne $after.Endpoint -or $media.InstanceId -ine $recheck.InstanceId -or
    $media.Inf -ine $recheck.Inf -or $media.DriverVersion -ne $recheck.DriverVersion -or
    $media.InfSection -ne $recheck.InfSection -or ($media.HardwareIds -join '|') -ne ($recheck.HardwareIds -join '|')) {
    'INVALIDATED: endpoint or driver changed during review.' | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt')
    throw 'La salida o el controlador cambio durante la revision. Reintenta.'
}
$verify = Find-MicrosoftTool 'infverif.exe'
$catTool = Find-MicrosoftTool 'inf2cat.exe'
$component = 'Not generated: trusted WDK tools unavailable.'
if ($verify -and $catTool) {
    try {
        & (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory (Join-Path $root.FullName 'component-unsigned') -InfVerif $verify -Inf2Cat $catTool
        $component = 'Unsigned lab component generated; NOT installable.'
    } catch {
        $component = 'Component staging failed: ' + $_.Exception.Message
    }
}
$source = 'unknown'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $source = & git -C $PSScriptRoot rev-parse HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { $source = 'unknown' }
}
Assert-ReviewInputs
$status = @(
    'REVIEW ONLY - NOT INSTALLABLE',
    "Combined local native validation: $ValidateFirst",
    "Preflight SHA256: $((Get-FileHash -LiteralPath $preflight -Algorithm SHA256).Hash)",
    "Current source checkout: $source (does not establish binary provenance)",
    "Native DLL SHA256: $((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash)",
    "Preflight exit: $($first.Code)",
    "PnP matching drivers exit: $driverCode",
    "PnP interfaces exit: $interfaceCode",
    "Named INF copies complete: $infComplete",
    $component,
    'PnP inventory is not proof of complete installed extensions or endpoint-to-interface binding.',
    'Device-specific extension, production signing, rollback and physical playback acceptance remain required.'
)
$status | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
$status | Write-Output
Write-Output "Revision local: $($root.FullName)"
Write-Warning 'Los informes PnP pueden incluir identificadores del dispositivo. Comparte solo de forma privada. No se modifico el audio.'
