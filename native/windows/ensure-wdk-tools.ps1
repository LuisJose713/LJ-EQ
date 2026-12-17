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
function Find-LjeqKitTool([string]$Name) {
    $root = Get-LjeqKitRoot
    # Do not accidentally pick 28000 (VS 2026) or mix older kits.
    foreach ($directory in @('bin\10.0.26100.0','tools\10.0.26100.0','tools','bin')) {
        foreach ($arch in @('x64','x86')) {
            $path = Join-Path (Join-Path (Join-Path $root $directory) $arch) $Name
            if (-not (Test-LjeqMicrosoftExecutable $path)) { continue }
            if ($directory -notlike '*10.0.26100.0') {
                # Some tools have unversioned directories. Accept only a
                # verified 26100 file build rather than guessing by path.
                $version = (Get-Item -LiteralPath $path).VersionInfo
                if ($version.FileMajorPart -ne 10 -or $version.FileBuildPart -ne 26100) { continue }
            }
            return $path
        }
    }
    return $null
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
        Install-LjeqMicrosoftKit 'WDK'
        $state = Get-LjeqKitState
    }
    if (-not $state.SdkReady -or -not $state.InfVerif -or -not $state.Inf2Cat) {
        throw 'No se encontraron las herramientas Microsoft 26100 requeridas despues de la instalacion. No se preparara un paquete.'
    }
    Write-Host 'SDK/WDK compatibles verificados. No se instala ni registra ningun APO.'
    return $state
}
