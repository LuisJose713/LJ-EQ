# Developer-only endpoint FX baseline and post-rollback comparison.
# Reads Windows state and optionally writes a NEW local JSON report.
# Never modifies registry, certificates, devices, defaults or audio services.
# Compare example: -Endpoint '<exact ID>' -CompareWith baseline.json -ExpectedSha256 '<recorded hash>'
[CmdletBinding(DefaultParameterSetName='Capture')]
param(
    [Parameter(Mandatory)][string]$Endpoint,
    [Parameter(Mandatory,ParameterSetName='Capture')][string]$CaptureTo,
    [Parameter(Mandatory,ParameterSetName='Compare')][string]$CompareWith,
    [Parameter(Mandatory,ParameterSetName='Compare')][ValidatePattern('\A[0-9a-fA-F]{64}\z')][string]$ExpectedSha256
)
$ErrorActionPreference = 'Stop'
if ($Endpoint -notmatch '^\{0\.0\.0\.00000000\}\.\{[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\}$') {
    throw 'Expected an exact render MMDevice ID, not a friendly name.'
}
$Endpoint = $Endpoint.ToLowerInvariant()
$guid = $Endpoint.Substring($Endpoint.Length - 38)
$softwareId = 'SWD\MMDEVAPI\' + $Endpoint
$limit = 4MB
function Get-BaselineHash([byte[]]$Bytes) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($Bytes)).Replace('-','') }
    finally { $sha.Dispose() }
}
function Read-DeviceProperty([string]$Id,[string]$Key) {
    $p = @(Get-PnpDeviceProperty -InstanceId $Id -KeyName $Key -ErrorAction Stop)
    if ($p.Count -ne 1 -or $p[0].KeyName -ine $Key -or $null -eq $p[0].Data) {
        throw "PnP property unavailable: $Key"
    }
    # Preserve lists rather than letting PowerShell unwrap a single value.
    return ,$p[0].Data
}
function Read-Identity {
    $device = @(Get-PnpDevice -InstanceId $softwareId -PresentOnly -ErrorAction Stop)
    if ($device.Count -ne 1 -or $device[0].InstanceId -ine $softwareId) {
        throw 'Exact present software endpoint not found.'
    }
    $node = $softwareId
    $seen = @{}
    for ($depth=0; $depth -lt 16; $depth++) {
        if ($seen.ContainsKey($node)) { throw 'PnP parent cycle.' }
        $seen[$node] = $true
        $class = [string](Read-DeviceProperty $node 'DEVPKEY_Device_ClassGuid')
        if ($class.Trim('{}') -ieq '4d36e96c-e325-11ce-bfc1-08002be10318') {
            $media = @(Get-PnpDevice -InstanceId $node -PresentOnly -ErrorAction Stop)
            if ($media.Count -ne 1 -or $media[0].InstanceId -ine $node) {
                throw 'Exact present MEDIA devnode not found.'
            }
            $inf = [string](Read-DeviceProperty $node 'DEVPKEY_Device_DriverInfPath')
            $version = [string](Read-DeviceProperty $node 'DEVPKEY_Device_DriverVersion')
            $section = [string](Read-DeviceProperty $node 'DEVPKEY_Device_DriverInfSection')
            $ids = [string[]](Read-DeviceProperty $node 'DEVPKEY_Device_HardwareIds')
            if ($inf -notmatch '^[a-z0-9_.-]+\.inf$' -or -not $version -or -not $section -or
                $ids.Count -lt 1 -or $ids.Count -gt 128 -or @($ids | Where-Object { -not $_ }).Count) {
                throw 'Incomplete MEDIA driver identity.'
            }
            return [ordered]@{Endpoint=$Endpoint;MediaInstance=$node.ToLowerInvariant();
                DriverInf=$inf.ToLowerInvariant();DriverVersion=$version;DriverSection=$section;
                HardwareIds=@($ids)}
        }
        $node = [string](Read-DeviceProperty $node 'DEVPKEY_Device_Parent')
        if (-not $node -or $node.Length -gt 4096) { throw 'Invalid PnP parent.' }
    }
    throw 'No MEDIA ancestor within review bound.'
}
function Read-FxProperties {
    $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
        [Microsoft.Win32.RegistryHive]::LocalMachine,[Microsoft.Win32.RegistryView]::Registry64)
    try {
        $key = $base.OpenSubKey('SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Render\' + $guid + '\FxProperties',$false)
        if ($null -eq $key) { throw 'FX property store absent or inaccessible; baseline incomplete.' }
        try {
            if ($key.SubKeyCount -ne 0) { throw 'Nested FX properties require separate review.' }
            [string[]]$names = $key.GetValueNames()
            if ($names.Count -gt 512) { throw 'FX property inventory exceeds bound.' }
            [Array]::Sort($names,[StringComparer]::Ordinal)
            $values = @(
                foreach ($name in $names) {
                    $kind = $key.GetValueKind($name)
                    $data = $key.GetValue($name,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
                    if ($null -eq $data) { throw 'FX value disappeared during review.' }
                    switch ($kind.ToString()) {
                        'String' { $encoded = [string]$data }
                        'ExpandString' { $encoded = [string]$data }
                        'MultiString' { $encoded = @([string[]]$data) }
                        'Binary' { $encoded = [Convert]::ToBase64String([byte[]]$data) }
                        'DWord' { $encoded = ([int]$data).ToString([Globalization.CultureInfo]::InvariantCulture) }
                        'QWord' { $encoded = ([long]$data).ToString([Globalization.CultureInfo]::InvariantCulture) }
                        default { throw "Unsupported FX registry value kind: $kind" }
                    }
                    [ordered]@{Name=$name;Kind=$kind.ToString();Value=$encoded}
                }
            )
            return ,$values
        } finally { $key.Dispose() }
    } finally { $base.Dispose() }
}
function Read-Snapshot {
    $identity = Read-Identity
    $fx = Read-FxProperties
    $after = Read-Identity
    if (($identity | ConvertTo-Json -Depth 8 -Compress) -cne ($after | ConvertTo-Json -Depth 8 -Compress)) {
        throw 'Driver identity changed during review.'
    }
    $snapshot = [ordered]@{Schema='LJEQ-FX-BASELINE-1';Identity=$identity;FxValues=@($fx)}
    $json = $snapshot | ConvertTo-Json -Depth 8 -Compress
    if ([Text.Encoding]::UTF8.GetByteCount($json) -gt $limit) { throw 'Snapshot exceeds bound.' }
    return $json
}
# Two equal observations reduce stale evidence; this is not an atomic snapshot
# and .NET RegistryKey exposes decoded values, not byte-for-byte raw registry.
$first = Read-Snapshot
$second = Read-Snapshot
if ($first -cne $second) { throw 'FX configuration changed during review.' }
if ($PSCmdlet.ParameterSetName -eq 'Capture') {
    $path = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($CaptureTo)
    $bytes = [Text.UTF8Encoding]::new($false).GetBytes($first)
    $stream = [IO.File]::Open($path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
    try { $stream.Write($bytes,0,$bytes.Length); $stream.Flush($true) } finally { $stream.Dispose() }
    Write-Output ('Baseline saved: ' + $path)
    Write-Output ('Baseline SHA256: ' + (Get-BaselineHash $bytes))
} else {
    $file = Get-Item -LiteralPath $CompareWith
    if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $file.Length -le 0 -or $file.Length -gt $limit) { throw 'Invalid baseline file.' }
    # Hash and compare the same bounded bytes from one read-only handle.
    # The expected digest must come from the separately retained capture output.
    $stream = [IO.File]::Open($file.FullName,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try {
        $length = $stream.Length
        if ($length -le 0 -or $length -gt $limit) { throw 'Invalid baseline file length.' }
        $bytes = New-Object byte[] ([int]$length)
        $offset = 0
        while ($offset -lt $bytes.Length) {
            $count = $stream.Read($bytes,$offset,$bytes.Length-$offset)
            if ($count -le 0) { throw 'Baseline truncated during read.' }
            $offset += $count
        }
        if ($stream.ReadByte() -ne -1) { throw 'Baseline grew during read.' }
    } finally { $stream.Dispose() }
    if ((Get-BaselineHash $bytes) -ine $ExpectedSha256) {
        throw 'Baseline SHA256 mismatch. Do not use this file as rollback evidence.'
    }
    $baseline = [Text.UTF8Encoding]::new($false,$true).GetString($bytes)
    if ($baseline -cne $first) {
        throw 'Baseline differs: endpoint, driver identity or FX values changed. Do not overwrite or restore blindly.'
    }
    Write-Output 'Decoded FX property baseline and MEDIA identity match exactly.'
}
Write-Output 'REVIEW ONLY: no Windows settings changed.'
Write-Output 'Not a complete backup or rollback proof: CAPX stores, OEM packages, other endpoints, raw registry bytes and audible playback are outside this check.'
Write-Output 'Keep baseline private and retain its capture hash independently. Compare requires -ExpectedSha256. Use the same PowerShell version.'
