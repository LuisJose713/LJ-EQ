# Private development signing only. Does not install or trust any driver/cert.
# Run on the owner's Windows development machine, not in CI.
[CmdletBinding()]
param(
    [string]$CertificateThumbprint,
    [string]$InfVerif,
    [string]$Inf2Cat,
    [string]$SignTool,
    [switch]$Usb,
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
function Copy-ReviewedUsbExtension($Review,[string]$Destination) {
    $sourceDirectory = Get-Item -LiteralPath $Review.Directory
    if (-not $sourceDirectory.PSIsContainer -or ($sourceDirectory.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        @(Get-ChildItem -LiteralPath $sourceDirectory.FullName -Force).Count -ne 2) { throw 'Paquete USB inesperado.' }
    $folder = New-Item -ItemType Directory -Path $Destination -ErrorAction Stop
    foreach ($type in @('Inf','Catalog')) {
        $name = if ($type -eq 'Inf') { 'LJEQ-UsbRenderExtension.inf' } else { 'LJEQ-UsbRenderExtension.cat' }
        $item = Get-Item -LiteralPath (Join-Path $sourceDirectory.FullName $name)
        $expected = $Review.$type
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            $item.Length -le 0 -or $item.Length -gt 50MB -or $expected -notmatch '^[a-f0-9]{64}$' -or
            (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash -ine $expected) { throw "Cambio el archivo USB $name." }
        $path = Join-Path $folder.FullName $name
        [IO.File]::Copy($item.FullName,$path,$false)
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ine $expected) { throw "Copia USB distinta de $name." }
    }
}
function Assert-PrivateSigner([string]$Path,[string]$Thumbprint) {
    $signature = Get-AuthenticodeSignature -LiteralPath $Path
    if (-not $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine $Thumbprint -or
        (Get-CertificateSha256 $signature.SignerCertificate) -ine $digest -or
        $signature.Status -notin @('Valid','NotTrusted','UnknownError')) {
        throw "Firma de desarrollo no reconocida en $Path : $($signature.Status)"
    }
}
if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'La clave privada debe crearse solo en el PC del propietario.' }
if ($Usb) { $NoInstallTools = $true }
if (-not $NoInstallTools -and -not ($InfVerif -or $Inf2Cat -or $SignTool)) { $null = Ensure-LjeqKitTools }
$verify = Require-MicrosoftTool $InfVerif 'infverif.exe'
$catTool = Require-MicrosoftTool $Inf2Cat 'inf2cat.exe'
$sign = Require-MicrosoftTool $SignTool 'signtool.exe'
# Bind the lab artifact to the same clean tracked source before and after tests.
function Get-ReviewedSource {
    $revision = (& git -C $PSScriptRoot rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $revision -notmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') {
        throw 'No se pudo identificar el commit de la compilacion.'
    }
    $changes = @(& git -C $PSScriptRoot status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'La firma requiere archivos versionados sin cambios locales.' }
    return $revision
}
$testedSource = Get-ReviewedSource
# Test the exact native engine before signing any copy.
$review = $null
if ($Usb) {
    & (Join-Path $PSScriptRoot 'Preparar-integracion-native.ps1') -PrepareUsbSubmission -UsbReviewResult ([ref]$review)
    if (-not $review.Extension -or $review.Revision -cne $testedSource) { throw 'Revision USB incompleta o desactualizada.' }
} else {
    & (Join-Path $PSScriptRoot 'Validar-apo-propio.ps1')
}
$source = Join-Path $PSScriptRoot 'native-apo-local-build\Release\ljeq_apo_com_trial.dll'
$testedHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
$symbolSource = Join-Path $PSScriptRoot 'native-apo-local-build\Release\ljeq_apo_com_trial.pdb'
$symbolItem = Get-Item -LiteralPath $symbolSource
if ($symbolItem.PSIsContainer -or ($symbolItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $symbolItem.Length -le 0) {
    throw 'Simbolos privados del APO no disponibles.'
}
$symbolHash = (Get-FileHash -LiteralPath $symbolSource -Algorithm SHA256).Hash
if ($Usb -and ($testedHash -ine $review.Component.Dll -or $symbolHash -ine $review.Component.Pdb)) {
    throw 'La compilacion cambio despues de la revision USB.'
}
function Assert-TestedInputs {
    if ((Get-ReviewedSource) -cne $testedSource) { throw 'El commit cambio durante la firma.' }
    if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ine $testedHash) {
        throw 'La DLL de laboratorio cambio despues de las pruebas.'
    }
    if ((Get-FileHash -LiteralPath $symbolSource -Algorithm SHA256).Hash -ine $symbolHash) {
        throw 'Los simbolos privados cambiaron despues de las pruebas.'
    }
}
Assert-TestedInputs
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
    if ($record.Count -ne 2 -or $record[0] -notmatch '^[0-9A-Fa-f]{40}$' -or
        $record[1] -notmatch '^[0-9A-Fa-f]{64}$') { throw 'Registro local de identidad invalido.' }
    $savedPin = $record[0]; $savedDigest = $record[1]
    if ($CertificateThumbprint -and $CertificateThumbprint -ine $savedPin) {
        throw 'La huella indicada no coincide con la identidad privada registrada. No se cambia automaticamente.'
    }
    $CertificateThumbprint = $savedPin
}
if ($CertificateThumbprint) {
    if ($CertificateThumbprint -notmatch '^[0-9A-Fa-f]{40}$') { throw 'Huella de certificado invalida.' }
    $cert = Get-Item -LiteralPath "Cert:\CurrentUser\My\$CertificateThumbprint"
} else {
    $existing = @(Get-ChildItem -Path 'Cert:\CurrentUser\My' | Where-Object Subject -eq $subject)
    if ($existing.Count) {
        throw 'Ya existe un certificado de desarrollo LJ-EQ. Repite con -CertificateThumbprint y la huella revisada; no se creara otro.'
    }
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject -CertStoreLocation 'Cert:\CurrentUser\My' -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -NotAfter (Get-Date).AddYears(1)
}
if (-not $cert.HasPrivateKey -or $cert.Subject -ne $subject -or $cert.NotBefore -gt (Get-Date) -or $cert.NotAfter -le (Get-Date) -or
    -not (Test-LjeqCodeSigningUsage $cert)) { throw 'Certificado privado de desarrollo no valido.' }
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
# Preserve symbols separately from the three-member lab driver package.
$symbolsDir = New-Item -ItemType Directory -Path (Join-Path $root.FullName 'symbols-private')
$symbolCopy = Join-Path $symbolsDir.FullName 'ljeq_apo_com_trial.pdb'
Copy-Item -LiteralPath $symbolSource -Destination $symbolCopy
if ((Get-FileHash -LiteralPath $symbolCopy -Algorithm SHA256).Hash -ine $symbolHash) {
    throw 'La copia PDB no coincide con los simbolos de la compilacion.'
}
$dll = Join-Path $inputDir.FullName 'ljeq_apo_com_trial.dll'
Assert-TestedInputs
Copy-Item -LiteralPath $source -Destination $dll
if ((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -ine $testedHash) { throw 'La copia no coincide con la DLL probada.' }
Assert-TestedInputs
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$dll)
Assert-PrivateSigner $dll $pin
# Catalog generation must occur AFTER the embedded DLL signature.
$package = Join-Path $root.FullName 'component'
& (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory $package -InfVerif $verify -Inf2Cat $catTool
$catalog = Join-Path $package 'LJEQ-ApoComponent.cat'
$componentInf = Join-Path $package 'LJEQ-ApoComponent.inf'
if ($Usb -and (Get-FileHash -LiteralPath $componentInf -Algorithm SHA256).Hash -ine $review.Component.Inf) {
    throw 'El INF firmado debe coincidir con la revision del componente.'
}
Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$catalog)
Assert-PrivateSigner $catalog $pin
$stagedDll = Join-Path $package 'ljeq_apo_com_trial.dll'
if ((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -cne (Get-FileHash -LiteralPath $stagedDll -Algorithm SHA256).Hash) { throw 'DLL cambio al generar el catalogo.' }
# Keep trust policy intact. A self-signed development certificate normally
# fails Windows production policy; NEVER install it in Root or alter CI policy.
$checks = @()
$targets = @($catalog,$stagedDll)
$directories = @($package)
if ($Usb) {
    $extension = Join-Path $root.FullName 'extension'
    Copy-ReviewedUsbExtension $review.Extension $extension
    $usbInf = Join-Path $extension 'LJEQ-UsbRenderExtension.inf'
    $usbCatalog = Join-Path $extension 'LJEQ-UsbRenderExtension.cat'
    Assert-TestedInputs
    Invoke-Checked $sign @('sign','/s','My','/sha1',$pin,'/fd','SHA256',$usbCatalog)
    Assert-PrivateSigner $usbCatalog $pin
    if ((Get-FileHash -LiteralPath $usbInf -Algorithm SHA256).Hash -ine $review.Extension.Inf) { throw 'Cambio el INF USB.' }
    $targets += $usbCatalog
    $directories += $extension
}
# A policy rejection is evidence to report, never authorization to install.
$PSNativeCommandUseErrorActionPreference = $false
foreach ($target in $targets) {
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
if ($Usb) {
    & $sign verify /kp /v /c $usbCatalog $usbInf
    $checks += "USB INF catalog kernel-policy exit: $LASTEXITCODE"
    & (Join-Path $PSScriptRoot 'native\windows\review-apo-rollback.ps1') -Endpoint $review.Extension.Endpoint -CompareWith $review.Extension.Baseline -ExpectedSha256 $review.Extension.BaselineHash
}
$checks | Write-Output
Assert-TestedInputs
@('DEVELOPMENT ONLY - NOT INSTALLABLE / NOT DEPLOYMENT APPROVAL',"Source SHA: $testedSource","Tested unsigned DLL SHA256: $testedHash","Private PDB SHA256: $symbolHash","USB extension included: $Usb","Local signer: $pin","Local signer certificate SHA256: $digest",$checks) | Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
Get-ChildItem -LiteralPath $directories -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash)  $([IO.Path]::GetFileName($_.Path))" } |
    Set-Content -LiteralPath (Join-Path $root.FullName 'SHA256SUMS.txt') -Encoding UTF8
Write-Output "Paquete privado de laboratorio: $package"
if ($Usb) { Write-Output "Extension USB con firma privada: $extension" }
Write-Warning 'Solo firma local. No instalar. Falta confianza de Windows/PETrust y prueba fisica. No se cambio el audio ni la seguridad de Windows.'
