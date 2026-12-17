# Developer-only prerequisites for the Windows 11 native APO lab.
# Never installs an audio driver or changes Windows trust/security settings.
# Dot-sourcing only defines functions. Downloads require an explicit caller.
# Official VS 2022 supported SDK/WDK pair, Windows 11 26100.6584:
# https://learn.microsoft.com/en-us/windows-hardware/drivers/other-wdk-downloads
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
        $lines = @(& $verifier verify /pa /all /v $file.FullName 2>&1)
        $code = $LASTEXITCODE
        if ($Explain -or $code -ne 0) {
            Write-Host "Inf2Cat independent Authenticode verification (exit $code):"
            $lines | ForEach-Object { Write-Host $_ }
        }
        return (Test-LjeqInf2CatFallback ([string]$sig.Status) $sig.SignerCertificate.Subject ([string]$sig.SignatureType) $family $true $code)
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
