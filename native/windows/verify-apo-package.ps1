# Developer-only release gate. Never installs or signs a package.
# Requires trusted SDK/WDK tools and an explicit, reviewed package directory.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PackageDirectory,
    [Parameter(Mandatory)][string]$SignTool,
    [Parameter(Mandatory)][string]$InfVerif,
    # Independently retained hashes of the exact reviewed returned package.
    # Never generate these from the directory being verified in this invocation.
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedInfSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedCatalogSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedDllSha256,
    # Retain the exact tested unsigned binary outside the returned package.
    [Parameter(Mandatory)][string]$TestedUnsignedDll,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedUnsignedDllSha256,
    # Optional USB pair. Both INF hashes must be the independently retained
    # originals. Catalog and embedded DLL signatures change during signing.
    [ValidateNotNullOrEmpty()][string]$UsbExtensionDirectory,
    [ValidateNotNullOrEmpty()][string]$ExpectedUsbHardwareId,
    [ValidatePattern('\A[0-9A-Fa-f]{64}\z')][string]$ExpectedUsbInfSha256,
    [ValidatePattern('\A[0-9A-Fa-f]{64}\z')][string]$ExpectedUsbCatalogSha256
)
$ErrorActionPreference = 'Stop'
function Test-ApoUsbPairRequested($Parameters) {
    $keys = @('UsbExtensionDirectory','ExpectedUsbHardwareId','ExpectedUsbInfSha256','ExpectedUsbCatalogSha256')
    $present = @($keys | Where-Object { $Parameters.ContainsKey($_) })
    if ($present.Count -eq 0) { return $false }
    if ($present.Count -ne $keys.Count) { throw 'Incomplete USB verification arguments.' }
    return $true
}
$withUsb = Test-ApoUsbPairRequested $PSBoundParameters
$root = Get-Item -LiteralPath $PackageDirectory
if (-not $root.PSIsContainer -or ($root.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Expected an ordinary package directory.'
}
function ToolPath([string]$path, [string]$name) {
    $item = Get-Item -LiteralPath $path
    if ($item.PSIsContainer -or $item.Name -ine $name -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Invalid tool: $name" }
    $sig = Get-AuthenticodeSignature -FilePath $item.FullName
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch '(?:^|,\s*)O=Microsoft Corporation(?:,|$)') {
        throw "Tool signature not trusted: $name"
    }
    return $item.FullName
}
$sign = ToolPath $SignTool 'signtool.exe'
$verify = ToolPath $InfVerif 'infverif.exe'
# Restrict the lab input to a flat, isolated single-INF package; do not
# traverse links or silently ignore unsigned payloads or unexpected files.
$files = @(Get-ChildItem -LiteralPath $root.FullName -Force)
if ($files.Count -gt 64 -or $files.Count -lt 3) { throw 'Unexpected package size.' }
foreach ($f in $files) {
    if ($f.PSIsContainer -or ($f.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $f.Extension -notin @('.inf','.cat','.dll')) { throw "Unexpected package entry: $($f.Name)" }
}
$inf = @($files | Where-Object Extension -eq '.inf')
$cat = @($files | Where-Object Extension -eq '.cat')
$dll = @($files | Where-Object Extension -eq '.dll')
if ($inf.Count -ne 1 -or $cat.Count -ne 1 -or $dll.Count -ne 1 -or
    $dll[0].Name -ine 'ljeq_apo_com_trial.dll' -or
    $inf[0].Name -ine 'LJEQ-ApoComponent.inf' -or $cat[0].Name -ine 'LJEQ-ApoComponent.cat') {
    throw 'Expected exact LJ-EQ native component filenames.'
}
# Record the exact bytes being reviewed. This detects ordinary changes during
# verification; it is not a security boundary against concurrent hostile writes.
$before = @{}
foreach ($f in $files) { $before[$f.Name] = (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash }
# Independent identity check, not a substitute for trusted signatures.
function Assert-ReviewedPackageHashes([hashtable]$Actual,[hashtable]$Expected) {
    $names = @('LJEQ-ApoComponent.inf','LJEQ-ApoComponent.cat','ljeq_apo_com_trial.dll')
    if ($Actual.Count -ne $names.Count -or $Expected.Count -ne $names.Count) {
        throw 'Unexpected reviewed package hash count.'
    }
    foreach ($name in $names) {
        if (-not $Actual.ContainsKey($name) -or -not $Expected.ContainsKey($name) -or
            $Expected[$name] -notmatch '^[0-9A-Fa-f]{64}$' -or
            $Actual[$name] -ine $Expected[$name]) {
            throw "Reviewed package SHA256 mismatch: $name"
        }
    }
}
Assert-ReviewedPackageHashes $before @{
    'LJEQ-ApoComponent.inf'=$ExpectedInfSha256
    'LJEQ-ApoComponent.cat'=$ExpectedCatalogSha256
    'ljeq_apo_com_trial.dll'=$ExpectedDllSha256
}
# Strict x64 PE comparison for this specific lab build. Only the PE checksum,
# certificate directory entry, terminal certificate table and its zero alignment
# padding may differ. This is NOT an Authenticode hash or signature verifier.
# Any other transformation requires separate review, not automatic acceptance.
function Get-ApoPeLayout([byte[]]$Bytes,[bool]$Signed) {
    if ($Bytes.Length -lt 512 -or $Bytes.Length -gt 50MB -or [BitConverter]::ToUInt16($Bytes,0) -ne 0x5a4d) { throw 'Invalid APO PE.' }
    $pe = [BitConverter]::ToInt32($Bytes,60)
    if ($pe -lt 64 -or $pe -gt ($Bytes.Length-264) -or [BitConverter]::ToUInt32($Bytes,$pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($Bytes,$pe+4) -ne 0x8664 -or
        [BitConverter]::ToUInt16($Bytes,$pe+20) -lt 240 -or
        [BitConverter]::ToUInt16($Bytes,$pe+24) -ne 0x20b -or
        [BitConverter]::ToUInt32($Bytes,$pe+132) -lt 5) { throw 'Expected x64 PE32+ APO.' }
    $security = $pe+168
    $offset = [long][BitConverter]::ToUInt32($Bytes,$security)
    $length = [long][BitConverter]::ToUInt32($Bytes,$security+4)
    if ($Signed) {
        if ($offset -lt ($pe+264) -or ($offset % 8) -ne 0 -or $length -lt 8 -or
            ($offset+$length) -ne $Bytes.Length) { throw 'Expected terminal PE certificate table.' }
    } elseif ($offset -ne 0 -or $length -ne 0) { throw 'Expected unsigned tested APO.' }
    [pscustomobject]@{Checksum=$pe+88;Security=$security;CertificateOffset=$offset}
}
function Assert-ApoSignedPayload([byte[]]$Unsigned,[byte[]]$Returned) {
    $u = Get-ApoPeLayout $Unsigned $false
    $r = Get-ApoPeLayout $Returned $true
    if ($u.Checksum -ne $r.Checksum -or $u.Security -ne $r.Security -or
        $r.CertificateOffset -lt $Unsigned.Length -or $r.CertificateOffset -gt ($Unsigned.Length+7)) {
        throw 'Returned APO payload layout differs.'
    }
    # Compare hashes of exact prefix bytes after clearing only the fields
    # that signing changes. Do not alter the source or returned files.
    $left = [byte[]]($Unsigned.Clone())
    $right = New-Object byte[] $Unsigned.Length
    [Array]::Copy($Returned,$right,$Unsigned.Length)
    [Array]::Clear($left,$u.Checksum,4)
    [Array]::Clear($left,$u.Security,8)
    [Array]::Clear($right,$u.Checksum,4)
    [Array]::Clear($right,$u.Security,8)
    for ($i=$Unsigned.Length; $i -lt $r.CertificateOffset; $i++) {
        if ($Returned[$i] -ne 0) { throw 'Returned APO padding differs.' }
    }
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        if ([Convert]::ToBase64String($sha.ComputeHash($left)) -cne [Convert]::ToBase64String($sha.ComputeHash($right))) {
            throw 'Returned APO payload differs from tested binary.'
        }
    } finally { $sha.Dispose() }
}
$unsignedItem = Get-Item -LiteralPath $TestedUnsignedDll
if ($unsignedItem.PSIsContainer -or ($unsignedItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    $unsignedItem.Length -le 0 -or $unsignedItem.Length -gt 50MB -or $dll[0].Length -gt 50MB) { throw 'Invalid reviewed DLL size or path.' }
$unsignedBytes = [IO.File]::ReadAllBytes($unsignedItem.FullName)
$returnedBytes = [IO.File]::ReadAllBytes($dll[0].FullName)
$sha = [Security.Cryptography.SHA256]::Create()
try {
    if ([BitConverter]::ToString($sha.ComputeHash($unsignedBytes)).Replace('-','') -ine $ExpectedUnsignedDllSha256 -or
        [BitConverter]::ToString($sha.ComputeHash($returnedBytes)).Replace('-','') -ine $ExpectedDllSha256) {
        throw 'Reviewed DLL bytes differ from independent pins.'
    }
} finally { $sha.Dispose() }
Assert-ApoSignedPayload $unsignedBytes $returnedBytes
# Narrow, pure declaration check; this is not a full INF parser or signature test.
# InfVerif and independent signature checks remain mandatory.
function Assert-ApoInfDeclarations([string[]]$Lines,[string]$CatalogName) {
    $section = ''; $catalog = @(); $requests = @(); $attributes = @()
    $sectionCounts = @{'Version'=0;'SignatureAttributes'=0;'SignatureAttributes.PETrust'=0}
    foreach ($line in $Lines) {
        $line = ($line -split ';',2)[0].Trim()
        if ($line -match '^\[([^\]]+)\]$') {
            $section = $Matches[1]
            if ($sectionCounts.ContainsKey($section)) { $sectionCounts[$section]++ }
            continue
        }
        if (-not $line) { continue }
        if ($section -ieq 'Version' -and $line -match '^CatalogFile(?:\.[^=]+)?\s*=') {
            if ($line -notmatch '^CatalogFile\s*=\s*([A-Za-z0-9_.-]+\.cat)$') { throw 'Ambiguous catalog directive.' }
            $catalog += $Matches[1]
        }
        if ($section -ieq 'SignatureAttributes') { $requests += $line }
        if ($section -ieq 'SignatureAttributes.PETrust') { $attributes += $line }
    }
    if ($sectionCounts['Version'] -ne 1 -or $catalog.Count -ne 1 -or $catalog[0] -ine $CatalogName) {
        throw 'Catalog mismatch.'
    }
    if ($sectionCounts['SignatureAttributes'] -ne 1 -or $sectionCounts['SignatureAttributes.PETrust'] -ne 1 -or
        $requests.Count -ne 1 -or $requests[0] -notmatch '^ljeq_apo_com_trial\.dll\s*=\s*SignatureAttributes\.PETrust$' -or
        $attributes.Count -ne 1 -or $attributes[0] -notmatch '^PETrust\s*=\s*true$') {
        throw 'Expected one explicit PETrust request for the native DLL.'
    }
}
# Restrict this lab gate to the exact reviewed component template. Only
# the stamped DriverVer may differ; a signed foreign INF is not equivalent.
function Assert-ApoComponentTemplate([string[]]$Actual,[string[]]$Template) {
    if ($Actual.Count -ne $Template.Count) { throw 'Component INF differs from reviewed template.' }
    $stamps = 0
    for ($i=0; $i -lt $Template.Count; $i++) {
        if ($Template[$i] -cmatch '^DriverVer=') {
            $stamps++
            if ($Actual[$i] -cnotmatch '^DriverVer=\d{2}/\d{2}/\d{4},\d{1,5}\.\d{1,5}\.\d{1,5}\.0$') {
                throw 'Invalid component DriverVer.'
            }
        } elseif ($Actual[$i] -cne $Template[$i]) {
            throw 'Component INF differs from reviewed template.'
        }
    }
    if ($stamps -ne 1) { throw 'Invalid reviewed component template.' }
}
$actualLines = @(Get-Content -LiteralPath $inf[0].FullName)
Assert-ApoInfDeclarations $actualLines $cat[0].Name
Assert-ApoComponentTemplate $actualLines @(Get-Content -LiteralPath (Join-Path $PSScriptRoot 'LJEQ-ApoComponent.inf'))

# The extension may be stamped on another day, but both packages must
# carry the same version. Match the entire reviewed, render-only template.
function Assert-ApoUsbTemplate([string[]]$Lines,[string[]]$Template,[string]$HardwareId,[string[]]$Component) {
    if ($HardwareId -notmatch '\AUSB\\VID_[0-9a-f]{4}&PID_[0-9a-f]{4}&REV_[0-9a-f]{4}&MI_[0-9a-f]{2}\z') {
        throw 'Expected one exact USB revision and interface.'
    }
    if ($Lines.Count -ne $Template.Count) { throw 'USB INF differs from reviewed template.' }
    $stamps = @($Lines | Where-Object { $_ -cmatch '^DriverVer=' })
    $versions = @($Component | Where-Object { $_ -cmatch '^DriverVer=' })
    if ($stamps.Count -ne 1 -or $versions.Count -ne 1) { throw 'Invalid USB DriverVer.' }
    $stamp = [regex]::Match($stamps[0],'\ADriverVer=([0-9]{2}/[0-9]{2}/[0-9]{4}),([0-9]{1,5}\.[0-9]{1,5}\.[0-9]{1,5}\.0)\z')
    if (-not $stamp.Success) { throw 'Invalid USB DriverVer.' }
    $stampDate = $stamp.Groups[1].Value
    $version = $stamp.Groups[2].Value
    $date = [datetime]::MinValue
    if (-not [datetime]::TryParseExact($stampDate,'MM/dd/yyyy',[Globalization.CultureInfo]::InvariantCulture,
            [Globalization.DateTimeStyles]::None,[ref]$date) -or
        @($version.Split('.') | Where-Object { [int]$_ -gt 65535 }).Count -or
        $versions[0].Split(',')[-1] -cne $version) { throw 'Invalid or mismatched USB package version.' }
    $pattern = $Template -join [char]10
    if ([regex]::Matches($pattern,'@EXACT_HARDWARE_ID@').Count -ne 1 -or
        [regex]::Matches($pattern,'@DRIVER_VERSION@').Count -ne 1) { throw 'Invalid USB review template.' }
    $rendered = $pattern.Replace('@EXACT_HARDWARE_ID@',$HardwareId.ToUpperInvariant()).Replace('@DRIVER_VERSION@',"$stampDate,$version")
    if (-not [string]::Equals(($Lines -join [char]10),$rendered,[StringComparison]::Ordinal)) {
        throw 'USB INF differs from reviewed template.'
    }
}
function Get-ReviewedUsbPairFiles([string]$Directory,[string]$InfPin,[string]$CatalogPin) {
    $folder = Get-Item -LiteralPath $Directory -Force
    if (-not $folder.PSIsContainer -or ($folder.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Invalid USB extension directory.'
    }
    $members = @(Get-ChildItem -LiteralPath $folder.FullName -Force)
    $expected = @{'LJEQ-UsbRenderExtension.inf'=$InfPin; 'LJEQ-UsbRenderExtension.cat'=$CatalogPin}
    if ($members.Count -ne $expected.Count) { throw 'Unexpected USB package inventory.' }
    $result = @{}
    foreach ($entry in $members) {
        if ($entry.PSIsContainer -or ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            -not $expected.ContainsKey($entry.Name) -or $entry.Length -le 0 -or $entry.Length -gt 50MB -or
            ($entry.Extension -ieq '.inf' -and $entry.Length -gt 8MB)) { throw 'Invalid USB package member.' }
        if ((Get-FileHash -LiteralPath $entry.FullName -Algorithm SHA256).Hash -ine $expected[$entry.Name]) {
            throw "USB package SHA256 mismatch: $($entry.Name)"
        }
        $result[$entry.Name] = $entry
        $expected.Remove($entry.Name)
    }
    if ($expected.Count) { throw 'Missing USB package member.' }
    return [pscustomobject]@{Inf=$result['LJEQ-UsbRenderExtension.inf']; Catalog=$result['LJEQ-UsbRenderExtension.cat']}
}
if ($withUsb) {
    $usb = Get-ReviewedUsbPairFiles $UsbExtensionDirectory $ExpectedUsbInfSha256 $ExpectedUsbCatalogSha256
    $usbLines = @(Get-Content -LiteralPath $usb.Inf.FullName)
    $usbTemplate = @(Get-Content -LiteralPath (Join-Path $PSScriptRoot 'USB-ApoExtension.inf.template'))
    Assert-ApoUsbTemplate $usbLines $usbTemplate $ExpectedUsbHardwareId $actualLines
}
function Assert-ApoDriverCatalog($InfFile,$CatalogFile,[object[]]$Members) {
    Write-Output "Checking $($CatalogFile.Name)"
    & $verify /w $InfFile.FullName
    if ($LASTEXITCODE -ne 0) { throw "InfVerif failed: $LASTEXITCODE" }
    & $sign verify /kp /v $CatalogFile.FullName
    if ($LASTEXITCODE -ne 0) { throw "Catalog verification failed: $LASTEXITCODE" }
    # Inspect the actual returned catalog signer, not a certificate supplied
    # alongside the package. SignTool policy checks are still mandatory.
    # https://learn.microsoft.com/windows-hardware/drivers/dashboard/code-signing-validate
    $catalogSignature = Get-AuthenticodeSignature -LiteralPath $CatalogFile.FullName
    if ($catalogSignature.Status -ne 'Valid' -or -not $catalogSignature.SignerCertificate) {
        throw 'Returned catalog signer could not be verified.'
    }
    $certificate = $catalogSignature.SignerCertificate
    $eku = @($certificate.Extensions | Where-Object { $_.Oid.Value -eq '2.5.29.37' })
    if ($eku.Count -ne 1) { throw 'Missing unique catalog signing EKU extension.' }
    $decoded = [Security.Cryptography.X509Certificates.X509EnhancedKeyUsageExtension]::new($eku[0],$eku[0].Critical)
    $oids = @($decoded.EnhancedKeyUsages | ForEach-Object { $_.Value })
    if ('1.3.6.1.4.1.311.10.3.5' -notin $oids -and '1.3.6.1.4.1.311.10.3.5.1' -notin $oids) {
        throw 'No Windows hardware driver verification EKU found.'
    }
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $catalogSignerSha256 = [BitConverter]::ToString($sha.ComputeHash($certificate.RawData)).Replace('-','') }
    finally { $sha.Dispose() }
    Write-Output "Catalog signer SHA256: $catalogSignerSha256"
    Write-Output "Catalog signer EKU OIDs: $($oids -join ', ')"
    Write-Output 'Review the catalog signer and submission record against Microsoft evidence; EKU alone is not proof of PETrust.'
    foreach ($f in $Members) {
        & $sign verify /kp /v /c $CatalogFile.FullName $f.FullName
        if ($LASTEXITCODE -ne 0) { throw "Catalog member verification failed: $($f.Name)" }
    }
}
Assert-ApoDriverCatalog $inf[0] $cat[0] @($inf[0],$dll[0])
if ($withUsb) {
    Assert-ApoDriverCatalog $usb.Inf $usb.Catalog @($usb.Inf)
}
# Independently verify the embedded DLL signatures, not only catalog membership.
# Ordinary Authenticode and page-hash details do not certify PETrust/HLK.
& $sign verify /pa /all /ph /v $dll[0].FullName
if ($LASTEXITCODE -ne 0) { throw "Embedded DLL signature verification failed: $LASTEXITCODE" }
$after = @(Get-ChildItem -LiteralPath $root.FullName -Force)
if ($after.Count -ne $files.Count) { throw 'Package contents changed during verification.' }
foreach ($f in $after) {
    if ($f.PSIsContainer -or ($f.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        -not $before.ContainsKey($f.Name) -or
        (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash -ne $before[$f.Name]) {
        throw "Package entry changed during verification: $($f.Name)"
    }
}
if ($withUsb) {
    $null = Get-ReviewedUsbPairFiles $UsbExtensionDirectory $ExpectedUsbInfSha256 $ExpectedUsbCatalogSha256
    Write-Output 'USB extension and component verified against the supplied device ID and reviewed hashes. Live device not inspected.'
} else {
    Write-Output 'Component-only check. No USB extension verified.'
}
$after | ForEach-Object { [pscustomobject]@{Name=$_.Name;SHA256=$before[$_.Name]} } | Format-Table -AutoSize
Write-Output 'Reviewed package hashes, syntax, catalog membership and embedded Authenticode checks passed.'
Write-Output 'PETrust requested but NOT certified by this check; verify the Microsoft returned signature, certification evidence and protected-audio acceptance separately.'
Write-Output 'NOT deployment approval: OEM compatibility, Microsoft signing/HLK requirements, RT residency, rollback and physical playback remain separate gates.'
