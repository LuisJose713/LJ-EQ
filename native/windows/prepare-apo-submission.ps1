# Developer-only unsigned CAB preparation. No credentials, signing, upload
# or installation. Input must be the independently reviewed lab package.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PackageDirectory,
    [Parameter(Mandatory)][string]$SymbolsFile,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedInfSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedCatalogSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedDllSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedPdbSha256,
    [ValidateNotNullOrEmpty()][string]$UsbExtensionDirectory,
    [ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedUsbInfSha256,
    [ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedUsbCatalogSha256
)
$ErrorActionPreference = 'Stop'
if (($UsbExtensionDirectory -or $ExpectedUsbInfSha256 -or $ExpectedUsbCatalogSha256) -and
    (-not $UsbExtensionDirectory -or -not $ExpectedUsbInfSha256 -or -not $ExpectedUsbCatalogSha256)) {
    throw 'Paired review requires the USB directory and both USB hashes.'
}
function Copy-PinnedMember([string]$Source,[string]$Destination,[string]$Expected,[long]$Limit) {
    $item = Get-Item -LiteralPath $Source
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -le 0 -or $item.Length -gt $Limit) { throw 'Invalid submission member.' }
    if ((Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash -ine $Expected) { throw 'Submission source hash mismatch.' }
    Copy-Item -LiteralPath $item.FullName -Destination $Destination
    if ((Get-FileHash -LiteralPath $Destination -Algorithm SHA256).Hash -ine $Expected) { throw 'Submission copy hash mismatch.' }
}
# Inspect the unsigned CAB file table before extraction. Microsoft's
# submission format requires each driver under its own non-root directory.
# This narrow check accepts only a single unchained CAB, not arbitrary input.
function Assert-CabMemberPaths([string]$Path,[string[]]$Names,[string[]]$UsbNames=@()) {
    $allowed = @($Names | ForEach-Object { 'LJEQApoComponent\' + $_ })
    $allowed += @($UsbNames | ForEach-Object { 'LJEQUsbRenderExtension\' + $_ })
    $stream = [IO.File]::Open($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try {
        $reader = [IO.BinaryReader]::new($stream)
        if ($stream.Length -lt 36 -or $stream.Length -gt 320MB -or $reader.ReadUInt32() -ne 0x4643534D) { throw 'Invalid CAB header.' }
        $stream.Position = 8
        if ($reader.ReadUInt32() -ne $stream.Length) { throw 'CAB length mismatch.' }
        $stream.Position = 16
        $offset = $reader.ReadUInt32()
        $stream.Position = 26
        $folders = $reader.ReadUInt16()
        $count = $reader.ReadUInt16()
        $flags = $reader.ReadUInt16()
        if (-not $folders -or $count -ne $allowed.Count -or $flags -ne 0 -or $offset -lt 36 -or $offset -gt ($stream.Length-16)) {
            throw 'Unexpected CAB file table.'
        }
        $stream.Position = $offset
        $seen = @{}
        foreach ($unused in $allowed) {
            if ($stream.Position -gt ($stream.Length-17)) { throw 'Truncated CAB entry.' }
            $stream.Position += 16
            $nameBytes = [Collections.Generic.List[byte]]::new()
            do {
                $ch = $reader.ReadByte()
                if ($ch -eq 0) { break }
                if ($ch -gt 127 -or $nameBytes.Count -ge 128) { throw 'Invalid CAB member path.' }
                $nameBytes.Add($ch)
            } while ($true)
            $name = [Text.Encoding]::ASCII.GetString($nameBytes.ToArray())
            if ($name -cnotin $allowed -or $seen.ContainsKey($name)) { throw "Unexpected CAB member path: $name" }
            $seen[$name] = $true
        }
    } finally {
        $stream.Dispose()
    }
}
$package = Get-Item -LiteralPath $PackageDirectory
if (-not $package.PSIsContainer -or ($package.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Invalid component directory.' }
$names = @('LJEQ-ApoComponent.inf','LJEQ-ApoComponent.cat','ljeq_apo_com_trial.dll')
$files = @(Get-ChildItem -LiteralPath $package.FullName -Force)
if ($files.Count -ne 3 -or @($files | Where-Object { $_.Name -notin $names }).Count) { throw 'Unexpected component entries.' }
$usbNames = @()
if ($UsbExtensionDirectory) {
    $usb = Get-Item -LiteralPath $UsbExtensionDirectory
    if (-not $usb.PSIsContainer -or ($usb.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Invalid USB directory.' }
    $usbNames = @('LJEQ-UsbRenderExtension.inf','LJEQ-UsbRenderExtension.cat')
    $usbFiles = @(Get-ChildItem -LiteralPath $usb.FullName -Force)
    if ($usbFiles.Count -ne 2 -or @($usbFiles | Where-Object { $_.Name -notin $usbNames }).Count) { throw 'Unexpected USB entries.' }
}
if ([IO.Path]::GetFileName($SymbolsFile) -ine 'ljeq_apo_com_trial.pdb') { throw 'Expected native APO symbols.' }
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Output must be new.' }
$root = New-Item -ItemType Directory -Path $OutputDirectory
$stage = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'source')
$expected = @{
    'LJEQ-ApoComponent.inf'=$ExpectedInfSha256
    'LJEQ-ApoComponent.cat'=$ExpectedCatalogSha256
    'ljeq_apo_com_trial.dll'=$ExpectedDllSha256
    'ljeq_apo_com_trial.pdb'=$ExpectedPdbSha256
}
foreach ($name in $names) {
    Copy-PinnedMember (Join-Path $package.FullName $name) (Join-Path $stage.FullName $name) $expected[$name] 50MB
}
Copy-PinnedMember $SymbolsFile (Join-Path $stage.FullName 'ljeq_apo_com_trial.pdb') $ExpectedPdbSha256 256MB
if ($usbNames.Count) {
    $expected[$usbNames[0]] = $ExpectedUsbInfSha256
    $expected[$usbNames[1]] = $ExpectedUsbCatalogSha256
    foreach ($name in $usbNames) {
        Copy-PinnedMember (Join-Path $usb.FullName $name) (Join-Path $stage.FullName $name) $expected[$name] 50MB
    }
}
$makecab = Join-Path $env:windir 'System32\makecab.exe'
$expand = Join-Path $env:windir 'System32\expand.exe'
# Keep attestation folder names alphanumeric and under 40 characters.
# Only the CAB's internal directories change. INF/CAT filenames stay pinned.
# https://learn.microsoft.com/windows-hardware/drivers/dashboard/driver-signing-offerings
$directives = @(
    '.OPTION EXPLICIT',
    '.Set CabinetNameTemplate=LJEQ-APO-submission.cab',
    '.Set CabinetFileCountThreshold=0',
    '.Set FolderFileCountThreshold=0',
    '.Set FolderSizeThreshold=0',
    '.Set MaxCabinetSize=0',
    '.Set MaxDiskFileCount=0',
    '.Set DiskDirectoryTemplate=.',
    '.Set Cabinet=on',
    '.Set Compress=on',
    '.Set CompressionType=MSZIP',
    '.Set MaxDiskSize=0',
    '.Set DestinationDir=LJEQApoComponent'
)
foreach ($name in @($names + 'ljeq_apo_com_trial.pdb')) {
    $directives += ('source\' + $name)
}
if ($usbNames.Count) {
    $directives += '.Set DestinationDir=LJEQUsbRenderExtension'
    foreach ($name in $usbNames) { $directives += ('source\' + $name) }
}
$ddf = Join-Path $root.FullName 'submission.ddf'
[IO.File]::WriteAllLines($ddf,[string[]]$directives,[Text.Encoding]::ASCII)
Push-Location -LiteralPath $root.FullName
try {
    & $makecab /F submission.ddf
    if ($LASTEXITCODE -ne 0) { throw 'CAB creation failed.' }
    $cab = Get-Item -LiteralPath (Join-Path $root.FullName 'LJEQ-APO-submission.cab')
    if ($cab.PSIsContainer -or $cab.Length -le 0 -or $cab.Length -gt 320MB) { throw 'Unexpected CAB size.' }
    Assert-CabMemberPaths $cab.FullName @($names + 'ljeq_apo_com_trial.pdb') $usbNames
    # Extract only the newly created local CAB, then compare every member.
    $roundtrip = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'roundtrip')
    & $expand '-F:*' $cab.FullName $roundtrip.FullName
    if ($LASTEXITCODE -ne 0) { throw 'CAB roundtrip failed.' }
    $members = @(Get-ChildItem -LiteralPath $roundtrip.FullName -Recurse -File -Force)
    if ($members.Count -ne $expected.Count) { throw 'Unexpected CAB member count.' }
    $seen = @{}
    foreach ($member in $members) {
        if ($seen.ContainsKey($member.Name) -or -not $expected.ContainsKey($member.Name) -or
            ($member.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            (Get-FileHash -LiteralPath $member.FullName -Algorithm SHA256).Hash -ine $expected[$member.Name]) {
            throw 'CAB member identity mismatch.'
        }
        $seen[$member.Name] = $true
    }
    $hash = (Get-FileHash -LiteralPath $cab.FullName -Algorithm SHA256).Hash
    @('UNSIGNED SUBMISSION CANDIDATE - NOT INSTALLABLE',"CAB SHA256: $hash",
      "Includes USB render extension: $([bool]$usbNames.Count)",
      'Requires independently authorized EV signing and Microsoft submission.',
      'No deployment authorization or PETrust certification established.') |
        Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
    Write-Output "Unsigned CAB: $($cab.FullName)"
    Write-Output "SHA256: $hash"
} finally {
    Pop-Location
}
