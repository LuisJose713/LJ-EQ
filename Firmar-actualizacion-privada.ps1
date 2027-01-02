# Private personal Authenticode signing. Run as the normal Windows user.
# No key export, repository publication, driver changes or automatic elevation.
[CmdletBinding()]
param(
    [switch]$Initialize,
    [switch]$TrustCertificate,
    [switch]$Build,
    [switch]$CheckOnly,
    [string]$TimestampUrl = ''
)
$ErrorActionPreference = 'Stop'
if ($CheckOnly -and ($Initialize -or $TrustCertificate -or $Build)) { throw 'CheckOnly cannot modify signing state.' }
$subject = 'CN=LJ-EQ Studio Private'
$state = Join-Path $env:LOCALAPPDATA 'LJEQ-PrivateSigning'
$pinFile = Join-Path $state 'publisher-sha256.txt'
$thumbFile = Join-Path $state 'publisher-thumbprint.txt'
$publicFile = Join-Path $state 'publisher.cer'
function Get-CertificatePin($Certificate) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($Certificate.RawData)).Replace('-', '') }
    finally { $sha.Dispose() }
}
if ($Initialize) {
    if ((Test-Path -LiteralPath $pinFile) -or (Test-Path -LiteralPath $thumbFile)) {
        throw 'Signing identity already initialized. Do not replace the key automatically.'
    }
    if (Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $subject }) {
        throw 'Existing signing identity found without local pin. Recover the identity before creating another.'
    }
    New-Item -ItemType Directory -Path $state -Force | Out-Null
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject `
        -CertStoreLocation 'Cert:\CurrentUser\My' -KeyAlgorithm RSA -KeyLength 3072 `
        -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -NotAfter (Get-Date).AddYears(3)
    $pin = Get-CertificatePin $cert
    Export-Certificate -Cert $cert -FilePath $publicFile -Type CERT | Out-Null
    Set-Content -LiteralPath $pinFile -Value $pin -Encoding ASCII
    Set-Content -LiteralPath $thumbFile -Value $cert.Thumbprint -Encoding ASCII
    Write-Host "Private signing identity created. Public certificate SHA-256: $pin"
}
if (!(Test-Path -LiteralPath $pinFile) -or !(Test-Path -LiteralPath $thumbFile)) {
    throw 'Initialize the private signing identity first with -Initialize.'
}
$pin = (Get-Content -LiteralPath $pinFile -Raw).Trim()
$thumb = (Get-Content -LiteralPath $thumbFile -Raw).Trim()
if ($pin -notmatch '^[0-9A-Fa-f]{64}$' -or $thumb -notmatch '^[0-9A-Fa-f]{40}$') { throw 'Invalid local certificate identity.' }
$cert = Get-Item -LiteralPath "Cert:\CurrentUser\My\$thumb"
if (!$cert.HasPrivateKey -or $cert.Subject -ne $subject -or (Get-CertificatePin $cert) -ne $pin -or
    $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date)) {
    throw 'Private certificate unavailable, expired or inconsistent with the local pin.'
}
if ($TrustCertificate) {
    if (!(Test-Path -LiteralPath $publicFile)) { throw 'Missing public certificate.' }
    $public = [Security.Cryptography.X509Certificates.X509Certificate2]::new($publicFile)
    if ((Get-CertificatePin $public) -ne $pin -or $public.HasPrivateKey) { throw 'Unexpected public certificate.' }
    Write-Host "Trust this exact private code-signing certificate for the current user only: $pin"
    if ((Read-Host 'Type CONFIAR to confirm') -cne 'CONFIAR') { throw 'Trust not granted.' }
    foreach ($store in @('Root','TrustedPublisher')) {
        Import-Certificate -FilePath $publicFile -CertStoreLocation "Cert:\CurrentUser\$store" | Out-Null
    }
}
if (!$Build -and !$CheckOnly) {
    Write-Host "Certificate SHA-256: $pin"
    Write-Host "Public certificate: $publicFile"
    return
}
foreach ($store in @('Root','TrustedPublisher')) {
    $trusted = Get-Item -LiteralPath "Cert:\CurrentUser\$store\$thumb" -ErrorAction SilentlyContinue
    if (!$trusted -or (Get-CertificatePin $trusted) -ne $pin) { throw 'Trust the exact certificate with -TrustCertificate before building.' }
}
$signTool = Get-Command signtool.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if (!$signTool) {
    $sdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    $sdkTool = Get-ChildItem -Path "$sdk\*\x64\signtool.exe" -ErrorAction SilentlyContinue |
        Sort-Object FullName -Descending | Select-Object -First 1
    if ($sdkTool) { $signTool = Get-Command -Name $sdkTool.FullName -CommandType Application }
}
if (!$signTool) { throw 'Open Developer PowerShell for Visual Studio with the Windows SDK SignTool installed.' }
if ($TimestampUrl -and $TimestampUrl -notmatch '^https://[^/\s]+(?:/[^ \s]*)?$') { throw 'Timestamp URL must be HTTPS.' }
$version = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'native/VERSION') -Raw).Trim()
if ($version -notmatch '^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})$') { throw 'Invalid version.' }
if ($CheckOnly) {
    Write-Host "Verified private signing identity, trust and SignTool for $version. Nothing signed."
    return
}
& (Join-Path $PSScriptRoot 'Crear-native-installer.cmd') --build-only
if ($LASTEXITCODE -ne 0) { throw 'Build or tests failed.' }
$unsigned = Join-Path $PSScriptRoot "native-packages\LJ-EQ-Studio-$version-x64-Setup-UNSIGNED.exe"
$dir = Join-Path $state "releases\$version"
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$dest = Join-Path $dir "LJ-EQ-Studio-$version-x64-Setup.exe"
if (Test-Path -LiteralPath $dest) { throw 'A signed release already exists for this version. Bump the version; never silently replace it.' }
$stage = Join-Path $dir ("staging-" + [Guid]::NewGuid().ToString('N') + '.exe')
try {
    Copy-Item -LiteralPath $unsigned -Destination $stage
    $signArgs = @('sign','/fd','SHA256','/s','My','/sha1',$thumb)
    if ($TimestampUrl) { $signArgs += @('/tr',$TimestampUrl,'/td','SHA256') }
    $signArgs += $stage
    & $signTool.Source @signArgs
    if ($LASTEXITCODE -ne 0) { throw 'SignTool failed.' }
    & $signTool.Source verify /pa /v $stage
    if ($LASTEXITCODE -ne 0) { throw 'SignTool verification failed.' }
    $hash = (Get-FileHash -LiteralPath $stage -Algorithm SHA256).Hash
    & (Join-Path $PSScriptRoot 'native/windows/verify-studio-release.ps1') -Installer $stage -PublisherCertificateSha256 $pin -InstallerSha256 $hash -PrivatePersonalRelease
    Move-Item -LiteralPath $stage -Destination $dest
    Set-Content -LiteralPath (Join-Path $dir 'sha256.txt') -Value $hash -Encoding ASCII
    Write-Host "Signed private installer: $dest"
    Write-Host 'No release was uploaded. Physical upgrade testing remains required.'
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Force }
}
