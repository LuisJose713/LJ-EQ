# VB-CABLE Standard is donationware by VB-Audio. Contributions are welcome.
# https://www.vb-cable.com/  https://vb-audio.com/Services/licensing.htm
# Invoked by interactive Studio Setup after consent. Never install in CI.
[CmdletBinding()]
param([switch]$VerifyOnly)
$ErrorActionPreference = 'Stop'

function Test-LjeqCableInstalled {
    $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey('LocalMachine','Registry64')
    try {
        $key = $base.OpenSubKey('SYSTEM\CurrentControlSet\Services\VBAudioVACMME')
        if ($key) { $key.Dispose(); return $true }
    } finally { $base.Dispose() }
    return $false
}
function Assert-LjeqCableFile([string]$Path,[long]$Length,[string]$Hash) {
    $item = Get-Item -LiteralPath $Path -Force
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -ne $Length -or (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ine $Hash) {
        throw 'Unexpected VB-CABLE package. Nothing was launched.'
    }
}
function Expand-LjeqCable([string]$Archive,[string]$Destination) {
    Assert-LjeqCableFile $Archive 1324680 'BC44E8974191A5A2427D6C979E2DAB08DBB09925F3F435DFA2F0BA3E45B6EB90'
    if (Test-Path -LiteralPath $Destination) { throw 'Expected a fresh extraction directory.' }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($Archive,$Destination)
    $exe = Join-Path $Destination 'VBCABLE_Setup_x64.exe'
    Assert-LjeqCableFile $exe 937728 '734C35DFA6D98F48782A451633CEB471166EC70D60482FD89A1123D0EE3C4F41'
    return $exe
}
function Invoke-LjeqCableVendor([string]$Exe,[string]$Work,[bool]$CheckOnly) {
    $signature = Get-AuthenticodeSignature -LiteralPath $exe
    if ($signature.Status -ne 'Valid' -or -not $signature.SignerCertificate) { throw 'VB-CABLE signature verification failed.' }
    if ($CheckOnly -or (Test-LjeqCableInstalled)) { return 0 }
    $process = Start-Process -FilePath $exe -WorkingDirectory $work -ArgumentList @('-i','-h') -Wait -PassThru
    if ($process.ExitCode -notin @(0,3010)) { throw "VB-CABLE setup exit code $($process.ExitCode)." }
    if (-not (Test-LjeqCableInstalled)) { throw 'VB-CABLE service not found after setup.' }
    return 3010
}
function Invoke-LjeqCableSetup([bool]$CheckOnly) {
    if (-not $CheckOnly) {
        if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'Driver setup is disabled in CI.' }
        if (Test-LjeqCableInstalled) { return 0 }
        if (-not [Environment]::Is64BitProcess -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') { throw 'Windows x64 required.' }
        $user = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
        if (-not $user.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Administrator required.' }
    }
    $parent = if ($CheckOnly) { [IO.Path]::GetTempPath() } else { [Environment]::GetFolderPath('ProgramFiles') }
    if (-not $parent) { throw 'Staging directory unavailable.' }
    $stage = Join-Path $parent ('LJEQ-Cable-' + [guid]::NewGuid().ToString('N'))
    $null = New-Item -ItemType Directory -Path $stage -ErrorAction Stop
    try {
        $url = 'https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip'
        $archive = Join-Path $stage 'VBCABLE_Driver_Pack46.zip'
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $null = Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $archive -TimeoutSec 90 -MaximumRedirection 0
        $work = Join-Path $stage 'vendor'
        $exe = Expand-LjeqCable $archive $work
        return (Invoke-LjeqCableVendor $exe $work $CheckOnly)
    } finally {
        Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    }
}
if ($MyInvocation.InvocationName -ne '.') {
    try { exit (Invoke-LjeqCableSetup $VerifyOnly.IsPresent) }
    catch { Write-Error $_ -ErrorAction Continue; exit 1 }
}
