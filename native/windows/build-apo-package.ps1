# Build an unsigned laboratory component package using trusted WDK tools.
# No PnP install, registration, endpoint changes, certificate creation or signing.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ApoDll,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][string]$InfVerif,
    [string]$Inf2Cat,
    [switch]$ValidateInfOnly
)
$ErrorActionPreference = 'Stop'
function RequireTool([string]$path,[string]$name) {
    $item = Get-Item -LiteralPath $path
    if ($item.PSIsContainer -or $item.Name -ine $name -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Invalid tool: $name" }
    $signature = Get-AuthenticodeSignature -LiteralPath $item.FullName
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch '(?:^|,\s*)O=Microsoft Corporation(?:,|$)') {
        throw "Tool not trusted: $name"
    }
    $item.FullName
}
$verify = RequireTool $InfVerif 'infverif.exe'
if (-not $ValidateInfOnly -and [string]::IsNullOrWhiteSpace($Inf2Cat)) { throw 'Inf2Cat is required for full package generation.' }
$dll = Get-Item -LiteralPath $ApoDll
if ($dll.PSIsContainer -or $dll.Name -ine 'ljeq_apo_com_trial.dll' -or
    ($dll.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $dll.Length -lt 512 -or $dll.Length -gt 50MB) {
    throw 'Expected a bounded native APO DLL.'
}
$bytes = [IO.File]::ReadAllBytes($dll.FullName)
$pe = [BitConverter]::ToInt32($bytes,60)
if ($bytes[0] -ne 0x4d -or $bytes[1] -ne 0x5a -or $pe -lt 64 -or $pe -gt $bytes.Length-26 -or
    [BitConverter]::ToUInt32($bytes,$pe) -ne 0x4550 -or
    [BitConverter]::ToUInt16($bytes,$pe+4) -ne 0x8664 -or
    ([BitConverter]::ToUInt16($bytes,$pe+22) -band 0x2000) -eq 0 -or
    [BitConverter]::ToUInt16($bytes,$pe+24) -ne 0x20b) { throw 'Expected x64 PE32+ DLL.' }
$version = (Get-Content -LiteralPath (Join-Path $PSScriptRoot '../VERSION') -Raw).Trim()
if ($version -notmatch '^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})$' -or
    @($version.Split('.') | Where-Object { [int]$_ -gt 65535 }).Count) { throw 'Invalid package version.' }
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Output must be a new directory.' }
$root = New-Item -ItemType Directory -Path $OutputDirectory
$inf = Join-Path $root.FullName 'LJEQ-ApoComponent.inf'
$template = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'LJEQ-ApoComponent.inf') -Raw
if ([regex]::Matches($template,'(?m)^DriverVer=[^\r\n]+').Count -ne 1) { throw 'Unexpected INF template.' }
$date = [DateTime]::UtcNow.ToString('MM/dd/yyyy',[Globalization.CultureInfo]::InvariantCulture)
$rendered = $template -replace '(?m)^DriverVer=[^\r\n]+', "DriverVer=$date,$version.0"
[IO.File]::WriteAllText($inf,$rendered,[Text.Encoding]::ASCII)
[IO.File]::WriteAllBytes((Join-Path $root.FullName $dll.Name),$bytes)
& $verify /w $inf
if ($LASTEXITCODE -ne 0) { throw "InfVerif failed: $LASTEXITCODE. Not a deployment candidate." }
if ($ValidateInfOnly) {
    Write-Output 'INF syntax validation passed. No catalog generated; not an installable package.'
    return
}
$catalog = RequireTool $Inf2Cat 'inf2cat.exe'
& $catalog "/driver:$($root.FullName)" '/os:10_NI_X64'
if ($LASTEXITCODE -ne 0) { throw "Inf2Cat failed: $LASTEXITCODE." }
$cat = Join-Path $root.FullName 'LJEQ-ApoComponent.cat'
if (-not (Test-Path -LiteralPath $cat -PathType Leaf)) { throw 'Catalog was not generated.' }
$files = @(Get-ChildItem -LiteralPath $root.FullName -Force)
if ($files.Count -ne 3 -or @($files | Where-Object { $_.PSIsContainer -or $_.Name -notin @('LJEQ-ApoComponent.inf','LJEQ-ApoComponent.cat','ljeq_apo_com_trial.dll') }).Count) {
    throw 'Unexpected staged files.'
}
$files | Get-FileHash -Algorithm SHA256 | Format-Table -AutoSize
Write-Output 'Unsigned component generated. Lab-only; no endpoint extension, signing, or installation performed.'
