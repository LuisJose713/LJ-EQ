# Private development signing only. Does not install or trust any driver/cert.
# Run on the owner's Windows development machine, not in CI.
[CmdletBinding()]
param(
    [string]$CertificateThumbprint,
    [string]$InfVerif,
    [string]$Inf2Cat,
    [string]$SignTool,
    [switch]$NoInstallTools
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'native\windows\ensure-wdk-tools.ps1')
function Require-MicrosoftTool([string]$Explicit,[string]$Name) {
    $paths = @()
    if ($Explicit) { $paths = @($Explicit) }
    else {
        $found = Find-LjeqKitTool $Name
        if ($found) { $paths = @($found) }
    }
    foreach ($path in $paths) {
        $item = Get-Item -LiteralPath $path
        if ($item.PSIsContainer -or $item.Name -ine $Name -or
            ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { continue }
        if (Test-LjeqInstalledTool $item.FullName $true) {
            return $item.FullName
        }
    }
    throw "No se encontro $Name de Microsoft con firma valida. Instala SDK/WDK oficial o indica la ruta."
}
function Invoke-Checked([string]$Command,[string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command fallo: $LASTEXITCODE" }
}
function Assert-PrivateSigner([string]$Path,[string]$Thumbprint) {
    $signature = Get-AuthenticodeSignature -LiteralPath $Path
    if (-not $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine $Thumbprint -or
        $signature.Status -notin @('Valid','NotTrusted','UnknownError')) {
        throw "Firma de desarrollo no reconocida en $Path : $($signature.Status)"
    }
}
if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'La clave privada debe crearse solo en el PC del propietario.' }
if (-not $NoInstallTools -and -not ($InfVerif -or $Inf2Cat -or $SignTool)) { $null = Ensure-LjeqKitTools }
$verify = Require-MicrosoftTool $InfVerif 'infverif.exe'
$catTool = Require-MicrosoftTool $Inf2Cat 'inf2cat.exe'
$sign = Require-MicrosoftTool $SignTool 'signtool.exe'
# Test the exact native engine before signing any copy.
& (Join-Path $PSScriptRoot 'Validar-apo-propio.ps1')
$source = Join-Path $PSScriptRoot 'native-apo-local-build\Release\ljeq_apo_com_trial.dll'
$subject = 'CN=LJ-EQ Private Development'
$base = Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\PrivateAPO'
New-Item -ItemType Directory -Path $base -Force | Out-Null
$identityPath = Join-Path $base 'signing-identity.txt'
function Get-CertificateSha256($Certificate) {
    $sha256 = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha256.ComputeHash($Certificate.RawData)).Replace('-','') }
    finally { $sha256.Dispose() }
}
# Reuse only the explicitly pinned local identity. No trust-store changes.
$savedPin = $null
$savedDigest = $null
if (Test-Path -LiteralPath $identityPath) {
    $item = Get-Item -LiteralPath $identityPath
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -gt 256) { throw 'Registro local de identidad invalido.' }
    $record = @(Get-Content -LiteralPath $identityPath)
    if ($record.Count -ne 2 -or $record[0] -notmatch '^[0-9A-Fa-f]{40}
if (-not $cert.HasPrivateKey -or $cert.Subject -ne $subject -or $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date) -or
    -not ($cert.EnhancedKeyUsageList | Where-Object { $_.ObjectId -eq '1.3.6.1.5.5.7.3.3' })) { throw 'Certificado privado de desarrollo no valido.' }
$pin = $cert.Thumbprint
$digest = Get-CertificateSha256 $cert
if ($savedDigest -and $digest -ine $savedDigest) { throw 'El certificado no coincide con la huella SHA256 registrada.' }
if (-not $savedPin) {
    $bytes = [Text.Encoding]::ASCII.GetBytes("$pin`r`n$digest`r`n")
    $stream = [IO.File]::Open($identityPath,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
    try { $stream.Write($bytes,0,$bytes.Length); $stream.Flush($true) }
    finally { $stream.Dispose() }
}
Write-Output "Certificado privado local (huella para reutilizar): $pin"
Write-Output "Certificado SHA256: $digest"
$root = New-Item -ItemType Directory -Path (Join-Path $base ([Guid]::NewGuid().ToString('N')))
$inputDir = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'input')
$dll = Join-Path $inputDir.FullName 'ljeq_apo_com_trial.dll'
Copy-Item -LiteralPath $source -Destination $dll
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$dll)
Assert-PrivateSigner $dll $pin
# Catalog generation must occur AFTER the embedded DLL signature.
$package = Join-Path $root.FullName 'component'
& (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory $package -InfVerif $verify -Inf2Cat $catTool
$catalog = Join-Path $package 'LJEQ-ApoComponent.cat'
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$catalog)
Assert-PrivateSigner $catalog $pin
$stagedDll = Join-Path $package 'ljeq_apo_com_trial.dll'
if ((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -cne (Get-FileHash -LiteralPath $stagedDll -Algorithm SHA256).Hash) { throw 'DLL cambio al generar el catalogo.' }
# Keep trust policy intact. A self-signed development certificate normally
# fails Windows production policy; NEVER install it in Root or alter CI policy.
$checks = @()
foreach ($target in @($catalog,$stagedDll)) {
    & $sign verify /pa /v $target
    $checks += "$([IO.Path]::GetFileName($target)) Authenticode exit: $LASTEXITCODE"
}
# Public certificate only, outside the package. No private key export/import.
$publicCert = Join-Path $root.FullName 'LJ-EQ-development.cer'
[IO.File]::WriteAllBytes($publicCert,$cert.Export([Security.Cryptography.X509Certificates.X509ContentType]::Cert))
if ((Get-FileHash -LiteralPath $publicCert -Algorithm SHA256).Hash -ine $digest) {
    throw 'Certificado publico no coincide con la identidad registrada.'
}
foreach ($target in @((Join-Path $package 'LJEQ-ApoComponent.inf'),$stagedDll)) {
    & $sign verify /kp /v /c $catalog $target
    $checks += "$([IO.Path]::GetFileName($target)) catalog kernel-policy exit: $LASTEXITCODE"
}
$checks | Write-Output
$sha = 'unknown'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $sha = & git -C $PSScriptRoot rev-parse HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { $sha = 'unknown' }
}
@('DEVELOPMENT ONLY - NOT INSTALLABLE / NOT DEPLOYMENT APPROVAL',"Source SHA: $sha","Local signer: $pin","Local signer certificate SHA256: $digest",$checks) | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
Get-ChildItem -LiteralPath $package -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash)  $([IO.Path]::GetFileName($_.Path))" } |
    Set-Content -LiteralPath (Join-Path $root.FullName 'SHA256SUMS.txt') -Encoding UTF8
Write-Output "Paquete privado de laboratorio: $package"
Write-Warning 'No se registro ni activo el APO. Falta extension compatible, confianza de Windows/PETrust y prueba fisica. Ninguna proteccion fue modificada.'
 -or
        $record[1] -notmatch '^[0-9A-Fa-f]{64}
if (-not $cert.HasPrivateKey -or $cert.Subject -ne $subject -or $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date) -or
    -not ($cert.EnhancedKeyUsageList | Where-Object { $_.ObjectId -eq '1.3.6.1.5.5.7.3.3' })) { throw 'Certificado privado de desarrollo no valido.' }
$pin = $cert.Thumbprint
Write-Output "Certificado privado local (huella para reutilizar): $pin"
$base = Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\PrivateAPO'
New-Item -ItemType Directory -Path $base -Force | Out-Null
$root = New-Item -ItemType Directory -Path (Join-Path $base ([Guid]::NewGuid().ToString('N')))
$inputDir = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'input')
$dll = Join-Path $inputDir.FullName 'ljeq_apo_com_trial.dll'
Copy-Item -LiteralPath $source -Destination $dll
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$dll)
Assert-PrivateSigner $dll $pin
# Catalog generation must occur AFTER the embedded DLL signature.
$package = Join-Path $root.FullName 'component'
& (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory $package -InfVerif $verify -Inf2Cat $catTool
$catalog = Join-Path $package 'LJEQ-ApoComponent.cat'
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$catalog)
Assert-PrivateSigner $catalog $pin
$stagedDll = Join-Path $package 'ljeq_apo_com_trial.dll'
if ((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -cne (Get-FileHash -LiteralPath $stagedDll -Algorithm SHA256).Hash) { throw 'DLL cambio al generar el catalogo.' }
# Keep trust policy intact. A self-signed development certificate normally
# fails Windows production policy; NEVER install it in Root or alter CI policy.
$checks = @()
foreach ($target in @($catalog,$stagedDll)) {
    & $sign verify /pa /v $target
    $checks += "$([IO.Path]::GetFileName($target)) Authenticode exit: $LASTEXITCODE"
}
foreach ($target in @((Join-Path $package 'LJEQ-ApoComponent.inf'),$stagedDll)) {
    & $sign verify /kp /v /c $catalog $target
    $checks += "$([IO.Path]::GetFileName($target)) catalog kernel-policy exit: $LASTEXITCODE"
}
$checks | Write-Output
$sha = 'unknown'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $sha = & git -C $PSScriptRoot rev-parse HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { $sha = 'unknown' }
}
@('DEVELOPMENT ONLY - NOT INSTALLABLE / NOT DEPLOYMENT APPROVAL',"Source SHA: $sha","Local signer: $pin",$checks) | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
Get-ChildItem -LiteralPath $package -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash)  $([IO.Path]::GetFileName($_.Path))" } |
    Set-Content -LiteralPath (Join-Path $root.FullName 'SHA256SUMS.txt') -Encoding UTF8
Write-Output "Paquete privado de laboratorio: $package"
Write-Warning 'No se registro ni activo el APO. Falta extension compatible, confianza de Windows/PETrust y prueba fisica. Ninguna proteccion fue modificada.'
) { throw 'Registro local de identidad invalido.' }
    $savedPin = $record[0]; $savedDigest = $record[1]
    if ($CertificateThumbprint -and $CertificateThumbprint -ine $savedPin) {
        throw 'La huella indicada no coincide con la identidad privada registrada. No se cambia automaticamente.'
    }
    $CertificateThumbprint = $savedPin
}
if ($CertificateThumbprint) {
    if ($CertificateThumbprint -notmatch '^[0-9A-Fa-f]{40}
if (-not $cert.HasPrivateKey -or $cert.Subject -ne $subject -or $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date) -or
    -not ($cert.EnhancedKeyUsageList | Where-Object { $_.ObjectId -eq '1.3.6.1.5.5.7.3.3' })) { throw 'Certificado privado de desarrollo no valido.' }
$pin = $cert.Thumbprint
Write-Output "Certificado privado local (huella para reutilizar): $pin"
$base = Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\PrivateAPO'
New-Item -ItemType Directory -Path $base -Force | Out-Null
$root = New-Item -ItemType Directory -Path (Join-Path $base ([Guid]::NewGuid().ToString('N')))
$inputDir = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'input')
$dll = Join-Path $inputDir.FullName 'ljeq_apo_com_trial.dll'
Copy-Item -LiteralPath $source -Destination $dll
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$dll)
Assert-PrivateSigner $dll $pin
# Catalog generation must occur AFTER the embedded DLL signature.
$package = Join-Path $root.FullName 'component'
& (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory $package -InfVerif $verify -Inf2Cat $catTool
$catalog = Join-Path $package 'LJEQ-ApoComponent.cat'
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$catalog)
Assert-PrivateSigner $catalog $pin
$stagedDll = Join-Path $package 'ljeq_apo_com_trial.dll'
if ((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -cne (Get-FileHash -LiteralPath $stagedDll -Algorithm SHA256).Hash) { throw 'DLL cambio al generar el catalogo.' }
# Keep trust policy intact. A self-signed development certificate normally
# fails Windows production policy; NEVER install it in Root or alter CI policy.
$checks = @()
foreach ($target in @($catalog,$stagedDll)) {
    & $sign verify /pa /v $target
    $checks += "$([IO.Path]::GetFileName($target)) Authenticode exit: $LASTEXITCODE"
}
foreach ($target in @((Join-Path $package 'LJEQ-ApoComponent.inf'),$stagedDll)) {
    & $sign verify /kp /v /c $catalog $target
    $checks += "$([IO.Path]::GetFileName($target)) catalog kernel-policy exit: $LASTEXITCODE"
}
$checks | Write-Output
$sha = 'unknown'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $sha = & git -C $PSScriptRoot rev-parse HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { $sha = 'unknown' }
}
@('DEVELOPMENT ONLY - NOT INSTALLABLE / NOT DEPLOYMENT APPROVAL',"Source SHA: $sha","Local signer: $pin",$checks) | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
Get-ChildItem -LiteralPath $package -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash)  $([IO.Path]::GetFileName($_.Path))" } |
    Set-Content -LiteralPath (Join-Path $root.FullName 'SHA256SUMS.txt') -Encoding UTF8
Write-Output "Paquete privado de laboratorio: $package"
Write-Warning 'No se registro ni activo el APO. Falta extension compatible, confianza de Windows/PETrust y prueba fisica. Ninguna proteccion fue modificada.'
) { throw 'Huella de certificado invalida.' }
    $cert = Get-Item -LiteralPath "Cert:\CurrentUser\My\$CertificateThumbprint"
} else {
    # Never silently create another key if an unpinned identity already exists.
    $existing = @(Get-ChildItem -Path 'Cert:\CurrentUser\My' | Where-Object Subject -eq $subject)
    if ($existing.Count) {
        throw 'Ya existe un certificado de desarrollo LJ-EQ. Repite con -CertificateThumbprint y la huella revisada; no se creara otro.'
    }
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject -CertStoreLocation 'Cert:\CurrentUser\My' -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -NotAfter (Get-Date).AddYears(1)
}
if (-not $cert.HasPrivateKey -or $cert.Subject -ne $subject -or $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date) -or
    -not ($cert.EnhancedKeyUsageList | Where-Object { $_.ObjectId -eq '1.3.6.1.5.5.7.3.3' })) { throw 'Certificado privado de desarrollo no valido.' }
$pin = $cert.Thumbprint
Write-Output "Certificado privado local (huella para reutilizar): $pin"
$base = Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\PrivateAPO'
New-Item -ItemType Directory -Path $base -Force | Out-Null
$root = New-Item -ItemType Directory -Path (Join-Path $base ([Guid]::NewGuid().ToString('N')))
$inputDir = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'input')
$dll = Join-Path $inputDir.FullName 'ljeq_apo_com_trial.dll'
Copy-Item -LiteralPath $source -Destination $dll
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$dll)
Assert-PrivateSigner $dll $pin
# Catalog generation must occur AFTER the embedded DLL signature.
$package = Join-Path $root.FullName 'component'
& (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory $package -InfVerif $verify -Inf2Cat $catTool
$catalog = Join-Path $package 'LJEQ-ApoComponent.cat'
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$catalog)
Assert-PrivateSigner $catalog $pin
$stagedDll = Join-Path $package 'ljeq_apo_com_trial.dll'
if ((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -cne (Get-FileHash -LiteralPath $stagedDll -Algorithm SHA256).Hash) { throw 'DLL cambio al generar el catalogo.' }
# Keep trust policy intact. A self-signed development certificate normally
# fails Windows production policy; NEVER install it in Root or alter CI policy.
$checks = @()
foreach ($target in @($catalog,$stagedDll)) {
    & $sign verify /pa /v $target
    $checks += "$([IO.Path]::GetFileName($target)) Authenticode exit: $LASTEXITCODE"
}
foreach ($target in @((Join-Path $package 'LJEQ-ApoComponent.inf'),$stagedDll)) {
    & $sign verify /kp /v /c $catalog $target
    $checks += "$([IO.Path]::GetFileName($target)) catalog kernel-policy exit: $LASTEXITCODE"
}
$checks | Write-Output
$sha = 'unknown'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $sha = & git -C $PSScriptRoot rev-parse HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { $sha = 'unknown' }
}
@('DEVELOPMENT ONLY - NOT INSTALLABLE / NOT DEPLOYMENT APPROVAL',"Source SHA: $sha","Local signer: $pin",$checks) | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
Get-ChildItem -LiteralPath $package -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash)  $([IO.Path]::GetFileName($_.Path))" } |
    Set-Content -LiteralPath (Join-Path $root.FullName 'SHA256SUMS.txt') -Encoding UTF8
Write-Output "Paquete privado de laboratorio: $package"
Write-Warning 'No se registro ni activo el APO. Falta extension compatible, confianza de Windows/PETrust y prueba fisica. Ninguna proteccion fue modificada.'
