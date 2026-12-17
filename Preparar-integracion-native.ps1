# REVIEW ONLY: collect exact active render-device evidence and stage an
# unsigned component if trusted WDK tools are installed. No device writes.
[CmdletBinding()]
param([switch]$ValidateFirst,[switch]$NoInstallTools,[switch]$DiagnoseTools,[switch]$PrepareSubmission)
$ErrorActionPreference = 'Stop'
# A single developer review command; no implicit WDK provisioning, signing,
# upload, certificate trust changes, registration or device installation.
if ($PrepareSubmission) {
    if ($DiagnoseTools) { throw 'Choose tool diagnosis or combined submission review.' }
    if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'Combined review requires the owner development PC.' }
    $ValidateFirst = $true
    $NoInstallTools = $true
}
. (Join-Path $PSScriptRoot 'native\windows\ensure-wdk-tools.ps1')
if ($DiagnoseTools) { Show-LjeqKitDiagnostics; return }
$testedSource = $null
if ($ValidateFirst) {
    $testedSource = (& git -C $PSScriptRoot rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $testedSource -notmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') { throw 'No se pudo identificar el commit.' }
    $changes = @(& git -C $PSScriptRoot status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'La revision requiere archivos versionados sin cambios locales.' }
    # Explicit development workflow: provision only missing compatible tools.
    # Ordinary read-only review remains download-free; -NoInstallTools also
    # permits an offline lab build without changing the developer toolchain.
    if (-not $NoInstallTools) { $null = Ensure-LjeqKitTools }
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
$pdb = Join-Path $build 'ljeq_apo_com_trial.pdb'
function Get-ReviewArtifactHash([string]$Path,[long]$Limit) {
    $item = Get-Item -LiteralPath $Path
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -le 0 -or $item.Length -gt $Limit) { throw 'Invalid review artifact.' }
    return (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash
}
function Get-CombinedSubmissionPins([string]$Component,[string]$Symbols,[string]$DllHash,[string]$PdbHash) {
    $pins = @{
        Inf = Get-ReviewArtifactHash (Join-Path $Component 'LJEQ-ApoComponent.inf') 8MB
        Catalog = Get-ReviewArtifactHash (Join-Path $Component 'LJEQ-ApoComponent.cat') 50MB
        Dll = Get-ReviewArtifactHash (Join-Path $Component 'ljeq_apo_com_trial.dll') 50MB
        Pdb = Get-ReviewArtifactHash $Symbols 256MB
    }
    if ($pins.Dll -ine $DllHash -or $pins.Pdb -ine $PdbHash) { throw 'Submission differs from tested DLL or PDB.' }
    return $pins
}
$testedHashes = @{}
if ($ValidateFirst) {
    foreach ($file in @($preflight,$dll,$pdb)) {
        $testedHashes[$file] = Get-ReviewArtifactHash $file 256MB
    }
}
function Assert-ReviewInputs {
    if (-not $ValidateFirst) { return }
    $actual = (& git -C $PSScriptRoot rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $actual -cne $testedSource) { throw 'El commit cambio durante la validacion.' }
    $changes = @(& git -C $PSScriptRoot status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'El codigo versionado cambio durante la validacion.' }
    foreach ($file in @($preflight,$dll,$pdb)) {
        if ((Get-ReviewArtifactHash $file 256MB) -ine $testedHashes[$file]) { throw 'Un binario cambio durante la revision.' }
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
# Compare only stable routing evidence, not transient active stream effects
# or the current editable CAPX profile. Preserve ordered FX slot rows.
function Assert-StablePreflight($First,$Last) {
    if ($First.Endpoint -cne $Last.Endpoint -or $First.Code -ne $Last.Code) {
        throw 'Endpoint or preflight result changed.'
    }
    $pattern = '^(Mix: |Mix format supported: |FX slot |Legacy FX inventory complete: |Connected MEDIA interface |Protected audio test override check|Driver INF: |Driver INF section: |Driver version: |Hardware ID: )'
    $before = @($First.Lines | Where-Object { $_ -cmatch $pattern })
    $after = @($Last.Lines | Where-Object { $_ -cmatch $pattern })
    if (-not $before.Count -or $before.Count -ne $after.Count) { throw 'Routing evidence changed.' }
    for ($i=0; $i -lt $before.Count; $i++) {
        if ($before[$i] -cne $after[$i]) { throw 'Routing evidence changed.' }
    }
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
function Get-ReviewInfHash([string]$Path) {
    $item = Get-Item -LiteralPath $Path
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -le 0 -or $item.Length -gt 8MB) { throw 'INF fuera del limite de revision.' }
    return (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash
}
function Assert-ReviewInfCopies([string]$OriginalDirectory,[string]$CopyDirectory,[hashtable]$Expected) {
    $copies = @(Get-ChildItem -LiteralPath $CopyDirectory -Force)
    if ($copies.Count -ne $Expected.Count -or -not $Expected.Count) { throw 'Inventario INF cambio durante la revision.' }
    foreach ($file in $copies) {
        if ($file.Name -notmatch '^[A-Za-z0-9_.-]+\.inf$' -or -not $Expected.ContainsKey($file.Name) -or
            (Get-ReviewInfHash $file.FullName) -ine $Expected[$file.Name] -or
            (Get-ReviewInfHash (Join-Path $OriginalDirectory $file.Name)) -ine $Expected[$file.Name]) {
            throw "INF cambio durante la revision: $($file.Name)"
        }
    }
}
$reviewInfHashes = @{}
function Copy-ReviewInf([string]$Name,[string]$Destination) {
    if ($Name -notmatch '^[A-Za-z0-9_.-]+\.inf$') { throw 'INF no valido.' }
    $item = Get-Item -LiteralPath (Join-Path (Join-Path $env:windir 'INF') $Name)
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -le 0 -or $item.Length -gt 8MB) { throw 'INF fuera del limite de revision.' }
    $hash = Get-ReviewInfHash $item.FullName
    $copy = Join-Path $Destination $Name
    Copy-Item -LiteralPath $item.FullName -Destination $copy
    if ((Get-ReviewInfHash $copy) -ine $hash) { throw 'La copia INF no coincide con el original.' }
    $reviewInfHashes[$Name] = $hash
}
$first = Read-Preflight
$media = Resolve-Media $first.Endpoint
$root = New-Item -ItemType Directory -Path (Join-Path $env:LOCALAPPDATA ('LJ-EQ Studio\IntegrationReview\' + [guid]::NewGuid().ToString('N'))) -Force
'INCOMPLETE REVIEW - NOT INSTALLABLE' | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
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
$verify = Find-LjeqKitTool 'infverif.exe'
$catTool = Find-LjeqKitTool 'inf2cat.exe'
$component = 'Not generated: trusted WDK tools unavailable.'
$submissionStatus = 'Unsigned CAB preparation not requested.'
$submissionReady = $false
$submissionPins = $null
$cab = $null
$cabHash = $null
if ($PrepareSubmission) { $submissionStatus = 'BLOCKED: verified WDK tools unavailable.' }
if ($verify -and $catTool) {
    try {
        & (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory (Join-Path $root.FullName 'component-unsigned') -InfVerif $verify -Inf2Cat $catTool
        $component = 'Unsigned lab component generated; NOT installable.'
    } catch {
        $component = 'Component staging failed: ' + $_.Exception.Message
    }
    if ($PrepareSubmission) {
        try {
            Assert-ReviewInputs
            if ($component -ne 'Unsigned lab component generated; NOT installable.') { throw $component }
            $componentDir = Join-Path $root.FullName 'component-unsigned'
            $submissionPins = Get-CombinedSubmissionPins $componentDir $pdb $testedHashes[$dll] $testedHashes[$pdb]
            $submissionDir = Join-Path $root.FullName 'submission'
            & (Join-Path $PSScriptRoot 'native\windows\prepare-apo-submission.ps1') -PackageDirectory $componentDir -SymbolsFile $pdb -OutputDirectory $submissionDir -ExpectedInfSha256 $submissionPins.Inf -ExpectedCatalogSha256 $submissionPins.Catalog -ExpectedDllSha256 $submissionPins.Dll -ExpectedPdbSha256 $submissionPins.Pdb
            Assert-ReviewInputs
            $cab = Join-Path $submissionDir 'LJEQ-APO-submission.cab'
            $cabHash = Get-ReviewArtifactHash $cab 320MB
            $submissionReady = $true
            $submissionStatus = 'Unsigned submission CAB prepared; owner review and applicable Microsoft signing required.'
        } catch {
            $submissionStatus = 'BLOCKED: ' + $_.Exception.Message
        }
    }
}
$source = 'unknown'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $source = & git -C $PSScriptRoot rev-parse HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { $source = 'unknown' }
}
Assert-ReviewInputs
# Repeat routing inspection after staging, not only before a potentially
# long WDK operation. Invalidate the evidence if either snapshot differs.
try {
    $after = Read-Preflight
    Assert-StablePreflight $first $after
    $recheck = Resolve-Media $after.Endpoint
    if ($media.InstanceId -ine $recheck.InstanceId -or $media.Inf -ine $recheck.Inf -or
        $media.DriverVersion -cne $recheck.DriverVersion -or $media.InfSection -cne $recheck.InfSection -or
        $media.Provider -cne $recheck.Provider -or ($media.HardwareIds -join '|') -cne ($recheck.HardwareIds -join '|')) {
        throw 'Media identity changed.'
    }
} catch {
    'INVALIDATED: endpoint or driver changed during review.' | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt')
    throw
}
$after.Lines | Set-Content -LiteralPath (Join-Path $root.FullName 'preflight-recheck.txt') -Encoding UTF8
# Verify both the reviewed copies and the currently installed INF bytes.
# A successful comparison does not prove complete extension inventory.
try {
    Assert-ReviewInfCopies (Join-Path $env:windir 'INF') $infDir.FullName $reviewInfHashes
} catch {
    'INVALIDATED: INF evidence changed during review.' | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt')
    throw
}
$reviewInfHashes.GetEnumerator() | Sort-Object Name | ForEach-Object {
    "$($_.Value)  $($_.Name)"
} | Set-Content -LiteralPath (Join-Path $root.FullName 'INF-SHA256SUMS.txt') -Encoding UTF8
# Revalidate the exact CAB, staged members and tested binaries after the
# slow endpoint/INF recheck. A partial output never becomes a ready review.
Assert-ReviewInputs
if ($submissionReady) {
    $finalPins = Get-CombinedSubmissionPins $componentDir $pdb $testedHashes[$dll] $testedHashes[$pdb]
    foreach ($name in @('Inf','Catalog','Dll','Pdb')) {
        if ($finalPins[$name] -ine $submissionPins[$name]) { throw 'Submission member changed during final review.' }
    }
    if ((Get-ReviewArtifactHash $cab 320MB) -ine $cabHash) { throw 'CAB changed during final review.' }
}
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
    'Routing evidence revalidated after staging; see preflight-recheck.txt.',
    'Copied INF hashes revalidated against original files; see INF-SHA256SUMS.txt.',
    $component,
    $submissionStatus,
    'PnP inventory is not proof of complete installed extensions or endpoint-to-interface binding.',
    'Device-specific extension, production signing, rollback and physical playback acceptance remain required.'
)
if ($submissionReady) {
    $status += @("Unsigned CAB SHA256: $cabHash",
        "Tested DLL SHA256: $($submissionPins.Dll)",
        "Tested PDB SHA256: $($submissionPins.Pdb)",
        "Component INF SHA256: $($submissionPins.Inf)",
        "Component CAT SHA256: $($submissionPins.Catalog)",
        'Retain these hashes independently before any authorized signing.',
        'No signed device-specific extension, Microsoft return, CAPX access or physical playback proven.')
}
$status | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
$status | Write-Output
Write-Output "Revision local: $($root.FullName)"
if ($submissionReady) { Write-Output "Unsigned CAB: $cab" }
if ($PrepareSubmission -and -not $submissionReady) { throw "Preparacion incompleta. $submissionStatus Informe: $($root.FullName)" }
Write-Warning 'Los informes PnP pueden incluir identificadores del dispositivo. Comparte solo de forma privada. No se modifico el audio.'
