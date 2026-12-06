# Optional, interactive third-party dependency for the x64 Studio installer.
# Source and hash: https://sourceforge.net/projects/equalizerapo/files/1.4.2/EqualizerAPO-x64-1.4.2.exe/download
[CmdletBinding()]
param([switch]$VerifyOnly)
$ErrorActionPreference = 'Stop'
function Test-ExistingApo {
    $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine','Registry64')
    try {
        $key = $base.OpenSubKey('SOFTWARE\EqualizerAPO')
        if ($key) { $key.Dispose(); return $true }
    } finally { $base.Dispose() }
    $root = if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }
    return (Test-Path -LiteralPath (Join-Path $root 'EqualizerAPO'))
}
if (-not $VerifyOnly -and (Test-ExistingApo)) { Write-Output 'Equalizer APO already present; preserved.'; exit 0 }
$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $VerifyOnly -and -not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { Write-Error 'Administrator required.'; exit 1 }
if (-not [Environment]::Is64BitOperatingSystem -or $env:PROCESSOR_ARCHITECTURE -eq 'ARM64' -or $env:PROCESSOR_ARCHITEW6432 -eq 'ARM64') { exit 1 }
$root = if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }
$stageRoot = if ($VerifyOnly) { [IO.Path]::GetTempPath() } else { $root }
$stage = Join-Path $stageRoot ('LJEQ-Dependency-' + [Guid]::NewGuid().ToString('N'))
$url = 'https://downloads.sourceforge.net/project/equalizerapo/1.4.2/EqualizerAPO-x64-1.4.2.exe'
$hash = '7403BE7427BBE1936A40DDED082829B6E217FC4F5990FEE5CBA501F0AE055AFA'
$created = $false
try {
    New-Item -ItemType Directory -Path $stage -ErrorAction Stop | Out-Null
    $created = $true
    $exe = Join-Path $stage 'EqualizerAPO-x64-1.4.2.exe'
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $exe -TimeoutSec 180 -MaximumRedirection 8
    if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -cne $hash) { throw 'Equalizer APO download hash mismatch. Installer not executed.' }
    if ($VerifyOnly) { Write-Output 'Official Equalizer APO payload SHA-256 verified; no execution or audio changes.'; exit 0 }
    if (Test-ExistingApo) { exit 0 }
    # Run the original setup interactively. It handles license, device selection,
    # OEM effects and any required restart; never silently replace audio effects.
    $process = Start-Process -FilePath $exe -WorkingDirectory $stage -Wait -PassThru
    if ($process.ExitCode -notin @(0,3010)) { throw "External setup exit code: $($process.ExitCode)" }
    if (-not (Test-ExistingApo)) { throw 'External setup did not establish an installation.' }
    exit 0
} catch {
    Write-Error $_ -ErrorAction Continue
    exit 1
} finally {
    if ($created) { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue }
}
