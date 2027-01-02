# WDK validation of a local USB extension candidate. No install, signing,
# registry changes, trust changes, downloads or rebuilding the native DLL.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ReviewDirectory,
    [Parameter(Mandatory)][ValidatePattern('^USB\\VID_[0-9A-Fa-f]{4}&PID_[0-9A-Fa-f]{4}&REV_[0-9A-Fa-f]{4}&MI_[0-9A-Fa-f]{2}$')][string]$HardwareId,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedDllSha256,
    [ref]$ReviewResult
)
$ErrorActionPreference = 'Stop'
if ($PSBoundParameters.ContainsKey('ReviewResult')) { $ReviewResult.Value = $null }
function Render-UsbExtension([string]$Template,[string]$Hardware,[string]$DriverVersion) {
    if ($Hardware -notmatch '^USB\\VID_[0-9A-Fa-f]{4}&PID_[0-9A-Fa-f]{4}&REV_[0-9A-Fa-f]{4}&MI_[0-9A-Fa-f]{2}$') { throw 'Require exact USB revision and interface hardware ID.' }
    if ($DriverVersion -notmatch '^\d{2}/\d{2}/\d{4},(?:0|[1-9]\d{0,4})(?:\.(?:0|[1-9]\d{0,4})){3}$' -or
        @($DriverVersion.Split(',')[1].Split('.') | Where-Object { [int]$_ -gt 65535 }).Count) { throw 'Invalid DriverVer.' }
    if ([regex]::Matches($Template,'@EXACT_HARDWARE_ID@').Count -ne 1 -or
        [regex]::Matches($Template,'@DRIVER_VERSION@').Count -ne 1) { throw 'Invalid review template.' }
    return $Template.Replace('@EXACT_HARDWARE_ID@',$Hardware.ToUpperInvariant()).Replace('@DRIVER_VERSION@',$DriverVersion)
}
function Get-UsbReviewMedia($Media,[string]$Hardware) {
    if ($Media.Inf -ine 'usbaudio2.inf' -or
        $Media.InstanceId -notmatch '^USB\\VID_[0-9A-Fa-f]{4}&PID_[0-9A-Fa-f]{4}&MI_[0-9A-Fa-f]{2}\\[^\\]+$' -or
        @($Media.HardwareIds | Where-Object { $_ -ieq $Hardware }).Count -ne 1 -or
        -not $Media.InfSection -or -not $Media.DriverVersion) { throw 'Review is not the exact USB Audio 2.0 device.' }
    $expectedPrefix = ($Hardware -replace '&REV_[0-9A-Fa-f]{4}','')
    if (-not $Media.InstanceId.StartsWith($expectedPrefix + '\',[StringComparison]::OrdinalIgnoreCase)) { throw 'USB interface identity mismatch.' }
    return [string]$Media.InstanceId
}
if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'Local device review only.' }
. (Join-Path $PSScriptRoot 'native\windows\ensure-wdk-tools.ps1')
$review = Get-Item -LiteralPath $ReviewDirectory
if (-not $review.PSIsContainer -or ($review.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Invalid review directory.' }
$report = Get-Content -LiteralPath (Join-Path $review.FullName 'STATUS.txt')
if ($report -notcontains 'REVIEW ONLY - NOT INSTALLABLE' -or $report -notcontains 'Combined local native validation: True' -or
    $report -notcontains "Tested DLL SHA256: $ExpectedDllSha256" -or
    $report -notcontains 'Named INF copies complete: True' -or
    $report -notcontains 'PnP matching drivers exit: 0' -or $report -notcontains 'PnP interfaces exit: 0') { throw 'Incomplete prior combined review.' }
$media = Get-Content -LiteralPath (Join-Path $review.FullName 'media.json') -Raw | ConvertFrom-Json
$instance = Get-UsbReviewMedia $media $HardwareId
$dll = Join-Path $review.FullName 'component-unsigned\ljeq_apo_com_trial.dll'
function Assert-UsbReviewInputs {
    if ((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -ine $ExpectedDllSha256) { throw 'Tested component hash mismatch.' }
    $present = @(Get-PnpDevice -PresentOnly -InstanceId $instance -ErrorAction Stop)
    if ($present.Count -ne 1 -or $present[0].InstanceId -ine $instance) { throw 'Reviewed USB device not present.' }
    foreach ($entry in @(
        @{Key='DEVPKEY_Device_DriverInfPath';Expected=$media.Inf},
        @{Key='DEVPKEY_Device_DriverInfSection';Expected=$media.InfSection},
        @{Key='DEVPKEY_Device_DriverVersion';Expected=$media.DriverVersion}
    )) {
        $actual = (Get-PnpDeviceProperty -InstanceId $instance -KeyName $entry.Key -ErrorAction Stop).Data
        if ([string]$actual -ine [string]$entry.Expected) { throw 'USB driver changed since review.' }
    }
    $live = @((Get-PnpDeviceProperty -InstanceId $instance -KeyName 'DEVPKEY_Device_HardwareIds' -ErrorAction Stop).Data)
    if (@($live | Where-Object { $_ -ieq $HardwareId }).Count -ne 1) { throw 'Live USB hardware mismatch.' }
    $infCopy = Join-Path $review.FullName 'inf-review\usbaudio2.inf'
    $infLive = Join-Path $env:windir 'INF\usbaudio2.inf'
    $hash = (Get-FileHash -LiteralPath $infCopy -Algorithm SHA256).Hash
    if ($report -notcontains 'Copied INF hashes revalidated against original files; see INF-SHA256SUMS.txt.' -or
        (Get-Content -LiteralPath (Join-Path $review.FullName 'INF-SHA256SUMS.txt')) -notcontains "$hash  usbaudio2.inf" -or
        (Get-FileHash -LiteralPath $infLive -Algorithm SHA256).Hash -ine $hash) { throw 'Original USB INF changed since review.' }
}
Assert-UsbReviewInputs
# Retain original endpoint baseline. This is comparison evidence, not a
# mechanism for restoring or replacing the original driver.
$lines = @(Get-Content -LiteralPath (Join-Path $review.FullName 'preflight-recheck.txt'))
$ids = @($lines | ForEach-Object { if ($_ -match '^Endpoint: (\{0\.0\.0\.00000000\}\.\{[0-9a-fA-F-]{36}\})$') { $Matches[1] } })
if ($ids.Count -ne 1) { throw 'Missing exact reviewed render endpoint.' }
$verify = Find-LjeqKitTool 'infverif.exe'
$catTool = Find-LjeqKitTool 'inf2cat.exe'
if (-not $verify -or -not $catTool -or -not (Test-LjeqInstalledTool $verify $true) -or
    -not (Test-LjeqInstalledTool $catTool $true)) { throw 'Verified WDK tools required; no tools installed.' }
$version = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'native\VERSION') -Raw).Trim()
$date = [DateTime]::UtcNow.ToString('MM/dd/yyyy',[Globalization.CultureInfo]::InvariantCulture)
$template = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'native\windows\USB-ApoExtension.inf.template') -Raw
$rendered = Render-UsbExtension $template $HardwareId "$date,$version.0"
$root = New-Item -ItemType Directory -Path (Join-Path $review.FullName ('USB-ExtensionReview-' + [Guid]::NewGuid().ToString('N')))
$status = Join-Path $root.FullName 'STATUS.txt'
'INCOMPLETE UNSIGNED REVIEW - DO NOT INSTALL' | Set-Content -LiteralPath $status -Encoding UTF8
$rollback = Join-Path $PSScriptRoot 'native\windows\review-apo-rollback.ps1'
$baseline = Join-Path $root.FullName 'render-baseline.json'
$capture = @(& $rollback -Endpoint $ids[0] -CaptureTo $baseline)
$capture | Write-Output
$digests = @($capture | ForEach-Object { if ($_ -match '^Baseline SHA256: ([a-f0-9]{64})$') { $Matches[1] } })
if ($digests.Count -ne 1) { throw 'Expected a single capture digest.' }
$package = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'extension-unsigned')
$inf = Join-Path $package.FullName 'LJEQ-UsbRenderExtension.inf'
[IO.File]::WriteAllText($inf,$rendered,[Text.Encoding]::ASCII)
$infHash = (Get-FileHash -LiteralPath $inf -Algorithm SHA256).Hash
& $verify /w $inf
if ($LASTEXITCODE -ne 0) { throw "Extension InfVerif failed ($LASTEXITCODE)." }
& $catTool "/driver:$($package.FullName)" '/os:10_NI_X64'
if ($LASTEXITCODE -ne 0) { throw "Extension Inf2Cat failed ($LASTEXITCODE)." }
$catalog = Join-Path $package.FullName 'LJEQ-UsbRenderExtension.cat'
$members = @(Get-ChildItem -LiteralPath $package.FullName -Force)
if ($members.Count -ne 2 -or @($members | Where-Object { $_.PSIsContainer -or ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $_.Name -notin @('LJEQ-UsbRenderExtension.inf','LJEQ-UsbRenderExtension.cat') -or $_.Length -le 0 }).Count -or
    (Get-FileHash -LiteralPath $inf -Algorithm SHA256).Hash -ine $infHash) { throw 'Unexpected extension package.' }
Assert-UsbReviewInputs
$catalogHash = (Get-FileHash -LiteralPath $catalog -Algorithm SHA256).Hash
& $rollback -Endpoint $ids[0] -CompareWith $baseline -ExpectedSha256 $digests[0]
@('UNSIGNED EXTENSION REVIEW - DO NOT INSTALL',
    "Component DLL SHA256: $ExpectedDllSha256",
    "Extension INF SHA256: $infHash",
    "Extension CAT SHA256: $catalogHash",
    "Render baseline SHA256: $($digests[0])",
    'WDK syntax and catalog generation passed; no installation or signature.',
    'Render SPEAKER association is a candidate only; verify hardware-end pin scope, capture isolation, software mix, CAPX and existing FX in an authorized lab.',
    'Baseline is evidence only, not a tested rollback.',
    'No production or protected-audio trust proven. Preserve current audio route.') | Set-Content -LiteralPath $status -Encoding UTF8
if ($PSBoundParameters.ContainsKey('ReviewResult')) {
    $ReviewResult.Value = [pscustomobject]@{
        Directory=$package.FullName; Inf=$infHash; Catalog=$catalogHash
        Endpoint=$ids[0]; Baseline=$baseline; BaselineHash=$digests[0]
    }
}
Write-Output "Revision de extension USB: $($root.FullName)"
Write-Warning 'Paquete sin firma. NO instalar; requiere firma compatible, revision de alcance y reversibilidad.'
