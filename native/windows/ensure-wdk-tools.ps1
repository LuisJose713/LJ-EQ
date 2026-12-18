# Developer-only prerequisites for the Windows 11 native APO lab.
# Never installs an audio driver or changes Windows trust/security settings.
# Dot-sourcing only defines functions. Downloads require an explicit caller.
# Official VS 2022 supported SDK/WDK pair, Windows 11 26100.6584:
# https://learn.microsoft.com/en-us/windows-hardware/drivers/other-wdk-downloads
# Decode the certificate itself. PowerShell's display projection of ObjectId
# differs between certificate providers and PowerShell versions.
function Test-LjeqCodeSigningUsage($Certificate) {
    try {
        $extensions = @($Certificate.Extensions | Where-Object { $_.Oid.Value -eq '2.5.29.37' })
        if ($extensions.Count -ne 1) { return $false }
        $eku = [Security.Cryptography.X509Certificates.X509EnhancedKeyUsageExtension]::new($extensions[0],$extensions[0].Critical)
        foreach ($usage in $eku.EnhancedKeyUsages) {
            if ($usage.Value -eq '1.3.6.1.5.5.7.3.3') { return $true }
        }
    } catch { return $false }
    return $false
}
function Test-LjeqMicrosoftExecutable([string]$Path) {
    try {
        $file = Get-Item -LiteralPath $Path -ErrorAction Stop
        if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) { return $false }
        $sig = Get-AuthenticodeSignature -LiteralPath $file.FullName -ErrorAction Stop
        return ($sig.Status -eq 'Valid' -and $sig.SignerCertificate -and
            $sig.SignerCertificate.Subject -match '(?:^|,\s*)O=Microsoft Corporation(?:,|$)')
    } catch { return $false }
}
function Get-LjeqKitRoot {
    Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Windows Kits\10'
}
# A WDK servicing release may place binaries in versioned bin, tools,
# or nested tools subdirectories. Version directories identify the SDK
# family; unversioned tools must establish it via file/product metadata.
function Test-LjeqToolFamily([string]$RelativePath,[int]$FileMajor,[int]$FileBuild,[int]$ProductMajor,[int]$ProductBuild) {
    $versions = @([regex]::Matches($RelativePath,'(?i)(?:^|\\)10\.0\.(\d+)\.\d+(?=\\|$)'))
    if ($versions.Count) {
        return (@($versions | Where-Object { $_.Groups[1].Value -ne '26100' }).Count -eq 0)
    }
    return (($FileMajor -eq 10 -and $FileBuild -eq 26100) -or
            ($ProductMajor -eq 10 -and $ProductBuild -eq 26100))
}
function Get-LjeqToolCandidates([string]$Name) {
    $root = Get-LjeqKitRoot
    # Fast, known Microsoft locations first, then search both tool trees.
    $seen = @{}
    foreach ($directory in @('bin\10.0.26100.0','tools\10.0.26100.0','tools','bin')) {
        foreach ($arch in @('x64','x86')) {
            $path = Join-Path (Join-Path (Join-Path $root $directory) $arch) $Name
            if (Test-Path -LiteralPath $path -PathType Leaf) {
                $seen[$path] = $true
                Get-Item -LiteralPath $path
            }
        }
    }
    foreach ($directory in @('bin','tools')) {
        $folder = Join-Path $root $directory
        if (-not (Test-Path -LiteralPath $folder -PathType Container)) { continue }
        foreach ($file in @(Get-ChildItem -LiteralPath $folder -Recurse -File -Filter $Name -ErrorAction SilentlyContinue | Sort-Object FullName)) {
            if ($seen.ContainsKey($file.FullName) -or $file.Directory.Name -notin @('x64','x86')) { continue }
            $seen[$file.FullName] = $true
            $file
        }
    }
}
# Keep bootstrapper and SignTool validation strict. Only the installed
# Inf2Cat with an identifiable Microsoft embedded signer and UnknownError
# may be retried with independently trusted SignTool. No warnings accepted.
function Test-LjeqInf2CatFallback([string]$Status,[string]$Subject,[string]$SignatureType,[bool]$Compatible,[bool]$TrustedVerifier,[int]$VerifyExit) {
    return ($Status -eq 'UnknownError' -and $SignatureType -eq 'Authenticode' -and
        $Subject -match '(?:^|,\s*)O=Microsoft Corporation(?:,|$)' -and
        $Compatible -and $TrustedVerifier -and $VerifyExit -eq 0)
}
# Read-only proof from the exact official Microsoft WDK NuGet release.
# No extracted tools, certificate-store changes, or Windows policy changes.
function Get-LjeqWdkEvidencePath {
    Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\ToolEvidence\microsoft.windows.wdk.x64.10.0.26100.6584.nupkg'
}
# The standalone Microsoft NuGet CLI runs on .NET Framework, which is
# already part of supported Windows 11. A dotnet host alone does not imply
# an installed .NET SDK; do not install an entire SDK for this verification.
function Get-LjeqNuGetVerifierPath {
    Join-Path $env:LOCALAPPDATA 'LJ-EQ Studio\ToolEvidence\nuget.exe'
}
function Initialize-LjeqNuGetVerifier {
    if ($env:CI -eq 'true' -or $env:GITHUB_ACTIONS -eq 'true') { throw 'No se descarga NuGet en CI.' }
    $path = Get-LjeqNuGetVerifierPath
    if (Test-LjeqMicrosoftExecutable $path) { return }
    if (Test-Path -LiteralPath $path) { throw 'NuGet en cache no supera la verificacion Microsoft. No se ejecutara.' }
    $directory = Split-Path -Parent $path
    New-Item -ItemType Directory -Path $directory -Force | Out-Null
    $temp = Join-Path $directory ([guid]::NewGuid().ToString('N') + '.download.exe')
    try {
        Write-Host 'Descargando NuGet CLI oficial de Microsoft (sin instalar SDK .NET)...'
        Invoke-WebRequest -Uri 'https://dist.nuget.org/win-x86-commandline/latest/nuget.exe' -OutFile $temp -UseBasicParsing -TimeoutSec 180 -MaximumRedirection 3 -ErrorAction Stop
        $size = (Get-Item -LiteralPath $temp).Length
        if ($size -lt 512 -or $size -gt 64MB -or -not (Test-LjeqMicrosoftExecutable $temp)) { throw 'NuGet CLI no supera verificacion de firma Microsoft o tamano.' }
        Move-Item -LiteralPath $temp -Destination $path -ErrorAction Stop
    } finally {
        if (Test-Path -LiteralPath $temp -PathType Leaf) { Remove-Item -LiteralPath $temp -Force -ErrorAction SilentlyContinue }
    }
    if (-not (Test-LjeqMicrosoftExecutable $path)) { throw 'No se pudo verificar NuGet CLI en cache.' }
}
function Get-LjeqNuGetVerifyArguments([string]$Package) {
    # Official NuGet.org repository signers (2021/2024) and Microsoft
    # author signer (2023) applicable to the exact 2025 WDK package.
    # https://devblogs.microsoft.com/dotnet/the-nuget-org-repository-signing-certificate-will-be-updated-as-soon-as-april-8th-2024/
    # https://devblogs.microsoft.com/dotnet/microsoft-author-signing-certificate-update-2023/
    @('verify','-Signatures',$Package,'-CertificateFingerprint',
      '5A2901D6ADA3D18260B9C6DFE2133C95D74B9EEF6AE0E5DC334C8454D1477DF4;1F4B311D9ACC115C8DC8018B5A49E00FCE6DA8E2855F9F014CA6F34570BC482D;566A31882BE208BE4422F7CFD66ED09F5D4524A5994F50CCC8B05EC0528C1353',
      '-NonInteractive','-ForceEnglishOutput','-Verbosity','detailed')
}
function Get-LjeqVerifiedInf2CatHashes {
    $package = Get-LjeqWdkEvidencePath
    if (-not (Test-Path -LiteralPath $package -PathType Leaf)) { return }
    $nuget = Get-LjeqNuGetVerifierPath
    if (-not (Test-LjeqMicrosoftExecutable $nuget)) { throw 'Falta NuGet CLI de Microsoft con firma valida. Ejecuta la preparacion automatica.' }
    $file = Get-Item -LiteralPath $package
    if (($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $file.Length -le 0 -or $file.Length -gt 256MB) { throw 'Paquete WDK fuera de los limites esperados.' }
    $stream = [IO.File]::Open($package,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try {
        $packageHash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash
        $stream.Position = 0
        if ($script:LjeqWdkEvidenceHash -eq $packageHash -and $script:LjeqWdkInf2CatHashes) { return $script:LjeqWdkInf2CatHashes }
        $PSNativeCommandUseErrorActionPreference = $false
        $old = $ErrorActionPreference
        try {
            $ErrorActionPreference = 'Continue'
            $verifyArgs = @(Get-LjeqNuGetVerifyArguments $package)
            $lines = @(& $nuget @verifyArgs 2>&1)
            $code = $LASTEXITCODE
        } finally { $ErrorActionPreference = $old }
        if ($code -ne 0 -or ($lines -join ' ') -match '(?i)\bNU3\d{3}\b|\bwarning\b|\berror\b') {
            $lines | ForEach-Object { Write-Host $_ }
            throw "La firma NuGet no se verifico sin advertencias (exit $code)."
        }
        Add-Type -AssemblyName System.IO.Compression
        $archive = [IO.Compression.ZipArchive]::new($stream,[IO.Compression.ZipArchiveMode]::Read,$true)
        try {
            $manifest = @($archive.Entries | Where-Object { $_.FullName -ieq 'Microsoft.Windows.WDK.x64.nuspec' })
            if ($manifest.Count -ne 1 -or $manifest[0].Length -gt 65536) { throw 'Identidad del paquete WDK no verificable.' }
            $ms = $manifest[0].Open()
            try {
                $settings = New-Object System.Xml.XmlReaderSettings
                $settings.DtdProcessing = [System.Xml.DtdProcessing]::Prohibit
                $settings.XmlResolver = $null
                $reader = [System.Xml.XmlReader]::Create($ms,$settings)
                try {
                    $xml = New-Object System.Xml.XmlDocument
                    $xml.XmlResolver = $null
                    $xml.Load($reader)
                    $id = $xml.SelectSingleNode("//*[local-name()='metadata']/*[local-name()='id']")
                    $version = $xml.SelectSingleNode("//*[local-name()='metadata']/*[local-name()='version']")
                    if ($id.InnerText -ine 'Microsoft.Windows.WDK.x64' -or $version.InnerText -ne '10.0.26100.6584') { throw 'Identidad WDK incorrecta.' }
                } finally { $reader.Dispose() }
            } finally { $ms.Dispose() }
            $hashes = @{}
            foreach ($entry in $archive.Entries) {
                if ($entry.FullName -notmatch '(?i)(?:^|/)(x86|x64)/inf2cat\.exe$') { continue }
                $arch = $Matches[1].ToLowerInvariant()
                if ($hashes.ContainsKey($arch) -or $entry.Length -le 0 -or $entry.Length -gt 32MB) { throw 'Inf2Cat ambiguo en el paquete oficial.' }
                $es = $entry.Open()
                try { $hashes[$arch] = (Get-FileHash -InputStream $es -Algorithm SHA256).Hash }
                finally { $es.Dispose() }
            }
            if (-not $hashes.Count) { throw 'Paquete oficial verificado, pero no contiene Inf2Cat en una ruta reconocida.' }
            $script:LjeqWdkEvidenceHash = $packageHash
            $script:LjeqWdkInf2CatHashes = $hashes
            Write-Host "Paquete oficial WDK 26100.6584 verificado. SHA256: $packageHash"
            return $hashes
        } finally { $archive.Dispose() }
    } finally { $stream.Dispose() }
}
function Initialize-LjeqWdkEvidence {
    if ($env:CI -eq 'true' -or $env:GITHUB_ACTIONS -eq 'true') { throw 'No se descargan paquetes WDK en CI.' }
    $package = Get-LjeqWdkEvidencePath
    if (-not (Test-Path -LiteralPath $package -PathType Leaf)) {
        $directory = Split-Path -Parent $package
        New-Item -ItemType Directory -Path $directory -Force | Out-Null
        $temp = Join-Path $directory ([guid]::NewGuid().ToString('N') + '.download')
        try {
            Write-Host 'Descargando evidencia oficial firmada WDK desde NuGet (aprox. 106 MB)...'
            Invoke-WebRequest -Uri 'https://api.nuget.org/v3-flatcontainer/microsoft.windows.wdk.x64/10.0.26100.6584/microsoft.windows.wdk.x64.10.0.26100.6584.nupkg' -OutFile $temp -UseBasicParsing -TimeoutSec 300 -MaximumRedirection 3 -ErrorAction Stop
            if ((Get-Item -LiteralPath $temp).Length -gt 256MB) { throw 'Descarga WDK excede limite.' }
            Move-Item -LiteralPath $temp -Destination $package -ErrorAction Stop
        } finally {
            if (Test-Path -LiteralPath $temp -PathType Leaf) { Remove-Item -LiteralPath $temp -Force -ErrorAction SilentlyContinue }
        }
    }
    Initialize-LjeqNuGetVerifier
    $hashes = Get-LjeqVerifiedInf2CatHashes
    if (-not $hashes) { throw 'No se pudo verificar el contenido oficial de Inf2Cat.' }
}
# SignTool wraps the diagnostic across lines (and can indent the continuation).
# Normalize whitespace only; do not broaden the allowed trust failure.
function Test-LjeqUntrustedRoot([int]$ExitCode,[string]$Details) {
    $normalized = ($Details -replace '\s+',' ').Trim()
    return ($ExitCode -eq 1 -and
        $normalized -match '(?i)terminated in a root certificate which is not trusted by the trust provider|0x800b0109' -and
        $normalized -notmatch '(?i)revoked|hash mismatch|0x800b010c|0x80096010')
}
function Test-LjeqExactWdkTool([string]$Path,[bool]$Explain) {
    try {
        $file = Get-Item -LiteralPath $Path
        if ($file.Name -ine 'inf2cat.exe' -or $file.Directory.Name -notin @('x86','x64')) { return $false }
        $hashes = Get-LjeqVerifiedInf2CatHashes
        $arch = $file.Directory.Name.ToLowerInvariant()
        if (-not $hashes -or -not $hashes.ContainsKey($arch)) {
            if ($Explain) { Write-Host "No hay evidencia verificada para Inf2Cat $arch." }
            return $false
        }
        $actual = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        $expected = $hashes[$arch]
        $match = $actual -ceq $expected
        if ($Explain -or $match) {
            Write-Host "Inf2Cat SHA256 instalado: $actual"
            Write-Host "Inf2Cat SHA256 paquete oficial ($arch): $expected"
            Write-Host "Inf2Cat coincide con paquete oficial firmado: $match"
        }
        return $match
    } catch {
        if ($Explain) { Write-Host "Evidencia WDK: $($_.Exception.Message)" }
        return $false
    }
}
function Test-LjeqInstalledTool([string]$Path,[bool]$Explain=$false) {
    if (Test-LjeqMicrosoftExecutable $Path) { return $true }
    try {
        $file = Get-Item -LiteralPath $Path -ErrorAction Stop
        if ($file.PSIsContainer -or $file.Name -ine 'inf2cat.exe' -or
            ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) { return $false }
        $root = (Get-LjeqKitRoot).TrimEnd('\') + '\'
        if (-not $file.FullName.StartsWith($root,[StringComparison]::OrdinalIgnoreCase)) { return $false }
        $relative = $file.FullName.Substring($root.Length)
        $version = $file.VersionInfo
        $family = Test-LjeqToolFamily $relative $version.FileMajorPart $version.FileBuildPart $version.ProductMajorPart $version.ProductBuildPart
        $sig = Get-AuthenticodeSignature -LiteralPath $file.FullName -ErrorAction Stop
        # Reject non-Microsoft, non-embedded, altered, unsigned or explicitly
        # untrusted signatures without invoking another verifier.
        if (-not $sig.SignerCertificate -or -not (Test-LjeqInf2CatFallback ([string]$sig.Status) $sig.SignerCertificate.Subject ([string]$sig.SignatureType) $family $true 0)) { return $false }
        $verifier = $null
        foreach ($candidate in @(Get-LjeqToolCandidates 'signtool.exe')) {
            if (Test-LjeqMicrosoftExecutable $candidate.FullName) { $verifier = $candidate.FullName; break }
        }
        if (-not $verifier) { return $false }
        # Prevent PowerShell 7 native-error preference from hiding the
        # verifier output; decide exclusively by the actual exit code.
        $PSNativeCommandUseErrorActionPreference = $false
        $old = $ErrorActionPreference
        try {
            $ErrorActionPreference = 'Continue'
            $lines = @(& $verifier verify /pa /all /v $file.FullName 2>&1)
            $code = $LASTEXITCODE
        } finally { $ErrorActionPreference = $old }
        if ($Explain -or $code -ne 0) {
            Write-Host "Inf2Cat independent Authenticode verification (exit $code):"
            $lines | ForEach-Object { Write-Host $_ }
        }
        if (Test-LjeqInf2CatFallback ([string]$sig.Status) $sig.SignerCertificate.Subject ([string]$sig.SignatureType) $family $true $code) { return $true }
        $details = $lines -join ' '
        if (Test-LjeqUntrustedRoot $code $details) {
            return (Test-LjeqExactWdkTool $file.FullName $Explain)
        }
        return $false
    } catch {
        if ($Explain) { Write-Host "Inf2Cat verification error: $($_.Exception.Message)" }
        return $false
    }
}
function Get-LjeqToolEvidence([string]$Name) {
    $root = Get-LjeqKitRoot
    foreach ($file in @(Get-LjeqToolCandidates $Name)) {
        $relative = $file.FullName.Substring($root.Length).TrimStart('\')
        $version = $file.VersionInfo
        $family = Test-LjeqToolFamily $relative $version.FileMajorPart $version.FileBuildPart $version.ProductMajorPart $version.ProductBuildPart
        $trusted = Test-LjeqInstalledTool $file.FullName
        [pscustomobject]@{Name=$Name; Path=$file.FullName; FileVersion=$version.FileVersion; ProductVersion=$version.ProductVersion; Compatible=$family; Trusted=$trusted}
    }
}
function Find-LjeqKitTool([string]$Name) {
    foreach ($item in @(Get-LjeqToolEvidence $Name)) {
        if ($item.Compatible -and $item.Trusted) { return $item.Path }
    }
    return $null
}
function Show-LjeqKitDiagnostics {
    foreach ($name in @('signtool.exe','infverif.exe','inf2cat.exe')) {
        $items = @(Get-LjeqToolEvidence $name)
        if (-not $items.Count) { Write-Host ("{0}: no encontrado" -f $name); continue }
        foreach ($item in $items) {
            $sig = Get-AuthenticodeSignature -LiteralPath $item.Path -ErrorAction SilentlyContinue
            Write-Host ("{0}: {1}; FileVersion={2}; ProductVersion={3}; compatible={4}; trusted={5}; signature={6}; signer={7}; signatureType={8}; message={9}" -f $name,$item.Path,$item.FileVersion,$item.ProductVersion,$item.Compatible,$item.Trusted,$sig.Status,$sig.SignerCertificate.Subject,$sig.SignatureType,$sig.StatusMessage)
            if ($name -eq 'inf2cat.exe' -and $item.Compatible -and $sig.Status -eq 'UnknownError') { $null = Test-LjeqInstalledTool $item.Path $true }
        }
    }
}
function Get-LjeqKitState {
    $root = Get-LjeqKitRoot
    $sign = Find-LjeqKitTool 'signtool.exe'
    [pscustomobject]@{
        SdkReady = [bool]($sign -and
            (Test-Path -LiteralPath (Join-Path $root 'Include\10.0.26100.0\um\Windows.h') -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $root 'Lib\10.0.26100.0\um\x64\kernel32.lib') -PathType Leaf))
        SignTool = $sign
        InfVerif = Find-LjeqKitTool 'infverif.exe'
        Inf2Cat = Find-LjeqKitTool 'inf2cat.exe'
    }
}
function Install-LjeqMicrosoftKit([ValidateSet('SDK','WDK')][string]$Kit) {
    if ($env:CI -eq 'true' -or $env:GITHUB_ACTIONS -eq 'true') {
        throw 'No se descargan ni instalan kits en CI.'
    }
    $url = if ($Kit -eq 'SDK') { 'https://go.microsoft.com/fwlink/?linkid=2338977' }
           else { 'https://go.microsoft.com/fwlink/?linkid=2335869' }
    $name = if ($Kit -eq 'SDK') { 'winsdksetup.exe' } else { 'wdksetup.exe' }
    $dir = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ('LJEQ-Kit-' + [guid]::NewGuid().ToString('N')))
    $installer = Join-Path $dir.FullName $name
    try {
        Write-Host "Descargando Microsoft $Kit 26100.6584 (Visual Studio 2022)..."
        Invoke-WebRequest -Uri $url -OutFile $installer -UseBasicParsing -TimeoutSec 180 -MaximumRedirection 5 -ErrorAction Stop
        if (-not (Test-LjeqMicrosoftExecutable $installer)) { throw "Firma Microsoft no valida: $name. No se ejecutara." }
        Write-Host "Instalando $Kit. Acepta UAC si Windows lo solicita. No se reiniciara automaticamente."
        $process = Start-Process -FilePath $installer -ArgumentList @('/passive','/norestart') -Verb RunAs -Wait -PassThru -ErrorAction Stop
        if ($process.ExitCode -in @(1641,3010)) { throw "$Kit requiere reiniciar Windows. Reinicia manualmente y repite el comando." }
        if ($process.ExitCode -ne 0) { throw "Instalacion Microsoft $Kit fallo (codigo $($process.ExitCode))." }
    } finally {
        # Only remove the bootstrapper in the directory owned by this call.
        if (Test-Path -LiteralPath $installer -PathType Leaf) { Remove-Item -LiteralPath $installer -Force -ErrorAction SilentlyContinue }
        Remove-Item -LiteralPath $dir.FullName -ErrorAction SilentlyContinue
    }
}
function Ensure-LjeqKitTools {
    $state = Get-LjeqKitState
    if (-not $state.SdkReady) {
        Install-LjeqMicrosoftKit 'SDK'
        $state = Get-LjeqKitState
        if (-not $state.SdkReady) { throw 'SDK 26100 no verificable despues de instalar. Revisa el resultado del instalador.' }
    }
    if (-not $state.InfVerif -or -not $state.Inf2Cat) {
        # A present compatible binary that fails trust validation is not
        # a missing dependency. Never reinstall repeatedly or bypass trust.
        foreach ($name in @('infverif.exe','inf2cat.exe')) {
            $existing = @(Get-LjeqToolEvidence $name | Where-Object Compatible)
            if ($existing.Count -and -not @($existing | Where-Object Trusted).Count) {
                if ($name -eq 'inf2cat.exe') {
                    Initialize-LjeqWdkEvidence
                    $state = Get-LjeqKitState
                    if ($state.InfVerif -and $state.Inf2Cat) {
                        Write-Host 'SDK/WDK verificados con evidencia oficial. No se registra ningun APO.'
                        return $state
                    }
                }
                Show-LjeqKitDiagnostics
                throw "Herramienta $name encontrada pero no confiable. No se ejecutara ni se reinstalara automaticamente."
            }
        }
        Install-LjeqMicrosoftKit 'WDK'
        $state = Get-LjeqKitState
    }
    if (-not $state.SdkReady -or -not $state.InfVerif -or -not $state.Inf2Cat) {
        Show-LjeqKitDiagnostics
        throw 'No se encontraron las herramientas Microsoft 26100 requeridas despues de la instalacion. Revisa el diagnostico anterior. No se preparara un paquete.'
    }
    Write-Host 'SDK/WDK compatibles verificados. No se instala ni registra ningun APO.'
    return $state
}
