# Read-only release verification gate. Does not download, sign, launch or install.
# Supply the certificate pin and artifact hash from a reviewed, independent
# trusted release record, never from the same untrusted download channel.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Installer,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{64}$')][string]$PublisherCertificateSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{64},
    [switch]$PrivatePersonalRelease
)
$ErrorActionPreference = 'Stop'
$item = Get-Item -LiteralPath $Installer
if ($item.PSIsContainer -or $item.Extension -ine '.exe' -or
    ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Expected an ordinary Windows installer executable.'
}
$path = $item.FullName
$before = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
if ($before -ine $InstallerSha256) { throw 'Installer SHA-256 does not match trusted release record.' }

$sig = Get-AuthenticodeSignature -LiteralPath $path
if ($sig.Status -ne 'Valid' -or -not $sig.SignerCertificate) {
    throw "Authenticode verification failed: $($sig.Status)"
}
if (-not $sig.TimeStamperCertificate -and -not $PrivatePersonalRelease) { throw 'A trusted timestamp is required for release.' }
$sha = [Security.Cryptography.SHA256]::Create()
try {
    $publisher = [BitConverter]::ToString($sha.ComputeHash($sig.SignerCertificate.RawData)).Replace('-', '')
} finally { $sha.Dispose() }
if ($publisher -ine $PublisherCertificateSha256) { throw 'Unexpected publisher certificate.' }

$after = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
if ($after -ine $before) { throw 'Installer changed during verification.' }

[pscustomobject]@{
    File = $path
    Sha256 = $after
    PublisherCertificateSha256 = $publisher
    Publisher = $sig.SignerCertificate.Subject
    AuthenticodeStatus = $sig.Status.ToString()
    Timestamped = [bool]$sig.TimeStamperCertificate
    PrivatePersonalRelease = [bool]$PrivatePersonalRelease
}
Write-Output 'Read-only release verification passed. Install/upgrade/rollback and device compatibility remain separate acceptance tests.'
)][string]$InstallerSha256,
    [switch]$PrivatePersonalRelease
)
$ErrorActionPreference = 'Stop'
$item = Get-Item -LiteralPath $Installer
if ($item.PSIsContainer -or $item.Extension -ine '.exe' -or
    ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Expected an ordinary Windows installer executable.'
}
$path = $item.FullName
$before = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
if ($before -ine $InstallerSha256) { throw 'Installer SHA-256 does not match trusted release record.' }

$sig = Get-AuthenticodeSignature -LiteralPath $path
if ($sig.Status -ne 'Valid' -or -not $sig.SignerCertificate) {
    throw "Authenticode verification failed: $($sig.Status)"
}
if (-not $sig.TimeStamperCertificate -and -not $PrivatePersonalRelease) { throw 'A trusted timestamp is required for release.' }
$sha = [Security.Cryptography.SHA256]::Create()
try {
    $publisher = [BitConverter]::ToString($sha.ComputeHash($sig.SignerCertificate.RawData)).Replace('-', '')
} finally { $sha.Dispose() }
if ($publisher -ine $PublisherCertificateSha256) { throw 'Unexpected publisher certificate.' }

$after = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
if ($after -ine $before) { throw 'Installer changed during verification.' }

[pscustomobject]@{
    File = $path
    Sha256 = $after
    PublisherCertificateSha256 = $publisher
    Publisher = $sig.SignerCertificate.Subject
    AuthenticodeStatus = $sig.Status.ToString()
    Timestamped = [bool]$sig.TimeStamperCertificate
    PrivatePersonalRelease = [bool]$PrivatePersonalRelease
}
Write-Output 'Read-only release verification passed. Install/upgrade/rollback and device compatibility remain separate acceptance tests.'
