# Owner-only signature of an explicitly reviewed CAB for Microsoft submission.
# No certificate creation, private key export, trust changes, upload or install.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)][string]$UnsignedCab,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedCabSha256,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{40}$')][string]$CertificateThumbprint,
    [Parameter(Mandatory)][ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedCertificateSha256,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$SignTool,
    # Optional RFC 3161 service selected by the certificate owner.
    [ValidateNotNullOrEmpty()][string]$TimestampUrl
)
$ErrorActionPreference='Stop'
if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'Signing is not permitted in CI.' }
function Get-ApoCabSigningPlan([string]$Thumbprint,[string]$Timestamp) {
    $signArgs = @('sign','/s','My','/sha1',$Thumbprint,'/fd','SHA256')
    $verifyArgs = @('verify','/pa','/v')
    $service = ''
    if ($Timestamp.Length) {
        $uri = $null
        if ($Timestamp -match '[\s"\\]' -or
            -not [Uri]::TryCreate($Timestamp,[UriKind]::Absolute,[ref]$uri) -or
            $uri.Scheme -notin @('http','https') -or -not $uri.Host -or
            $uri.UserInfo -or $uri.Fragment -or $uri.Query) {
            throw 'Invalid timestamp service URL.'
        }
        $service = $uri.AbsoluteUri
        $signArgs += @('/tr',$service,'/td','SHA256')
        # /tw makes a missing timestamp a warning (nonzero exit).
        $verifyArgs += '/tw'
    }
    return [pscustomobject]@{Sign=$signArgs; Verify=$verifyArgs; Service=$service}
}
$plan=Get-ApoCabSigningPlan $CertificateThumbprint $TimestampUrl
. (Join-Path $PSScriptRoot 'native\windows\ensure-wdk-tools.ps1')
if (-not $SignTool) { $SignTool=Find-LjeqKitTool 'signtool.exe' }
if (-not $SignTool) { throw 'Microsoft SignTool unavailable.' }
$tool=Get-Item -LiteralPath $SignTool
if ($tool.PSIsContainer -or $tool.Name -ine 'signtool.exe' -or
    ($tool.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    -not (Test-LjeqInstalledTool $tool.FullName $true)) { throw 'Untrusted SignTool.' }
$cab=Get-Item -LiteralPath $UnsignedCab
if ($cab.PSIsContainer -or $cab.Name -ine 'LJEQ-APO-submission.cab' -or
    ($cab.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $cab.Length -le 0 -or $cab.Length -gt 320MB) { throw 'Invalid reviewed CAB.' }
if ((Get-FileHash -LiteralPath $cab.FullName -Algorithm SHA256).Hash -ine $ExpectedCabSha256) { throw 'Unsigned CAB differs from review.' }
$cert=Get-Item -LiteralPath "Cert:\CurrentUser\My\$CertificateThumbprint"
function Get-CertHash($Certificate) {
    $sha=[Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash($Certificate.RawData)).Replace('-','') }
    finally { $sha.Dispose() }
}
if (-not $cert.HasPrivateKey -or $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date) -or
    $cert.Subject -eq $cert.Issuer -or
    -not (Test-LjeqCodeSigningUsage $cert) -or
    (Get-CertHash $cert) -ine $ExpectedCertificateSha256) { throw 'Certificate does not match a reviewed non-self-signed code signing identity.' }
# These local checks do not prove EV status or Partner Center eligibility.
# Confirm both independently before authorizing the signature.
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Output must be a new directory.' }
$action='Sign a separate CAB copy with the explicitly selected certificate'
if ($plan.Service) { $action+=" and request an RFC 3161 timestamp from $($plan.Service)" }
if (-not $PSCmdlet.ShouldProcess($cab.FullName,$action)) { return }
$root=New-Item -ItemType Directory -Path $OutputDirectory
$copy=Join-Path $root.FullName $cab.Name
Copy-Item -LiteralPath $cab.FullName -Destination $copy
if ((Get-FileHash -LiteralPath $copy -Algorithm SHA256).Hash -ine $ExpectedCabSha256) { throw 'CAB copy differs from review.' }
$existing=Get-AuthenticodeSignature -LiteralPath $copy
if ($existing.Status -ne 'NotSigned') { throw 'Expected a previously unsigned CAB.' }
$signArgs=$plan.Sign
$verifyArgs=$plan.Verify
& $tool.FullName @signArgs $copy
if ($LASTEXITCODE -ne 0) { throw "CAB signing failed: $LASTEXITCODE" }
& $tool.FullName @verifyArgs $copy
if ($LASTEXITCODE -ne 0) { throw "Signed CAB verification failed: $LASTEXITCODE" }
$signature=Get-AuthenticodeSignature -LiteralPath $copy
if ($signature.Status -ne 'Valid' -or -not $signature.SignerCertificate -or
    (Get-CertHash $signature.SignerCertificate) -ine $ExpectedCertificateSha256) { throw 'Unexpected CAB signature.' }
$stampEvidence='RFC 3161 timestamp not requested.'
if ($plan.Service) {
    if (-not $signature.TimeStamperCertificate) { throw 'Requested timestamp certificate was not returned.' }
    $stampEvidence="Timestamp certificate SHA256: $(Get-CertHash $signature.TimeStamperCertificate)"
}
if ((Get-FileHash -LiteralPath $cab.FullName -Algorithm SHA256).Hash -ine $ExpectedCabSha256) { throw 'Original CAB changed.' }
$signedHash=(Get-FileHash -LiteralPath $copy -Algorithm SHA256).Hash
@('SIGNED SUBMISSION CANDIDATE - NOT INSTALLABLE',
  "Original unsigned CAB SHA256: $ExpectedCabSha256",
  "Signed CAB SHA256: $signedHash",
  "Certificate SHA256: $ExpectedCertificateSha256",
  $stampEvidence,
  'EV eligibility and account authorization must be confirmed independently.',
  'No Microsoft upload, returned signature, PETrust approval or installation.') |
    Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
Write-Output "Signed CAB candidate: $copy"
Write-Output "SHA256: $signedHash"
