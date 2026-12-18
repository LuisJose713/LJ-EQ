# Offline tests only. Stub the operating system boundary before testing vendor setup.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../windows/install-vb-cable.ps1')
function Start-Process($FilePath,$WorkingDirectory,$ArgumentList,[switch]$Wait,[switch]$PassThru) {
    if ($FilePath -ne 'fixture.exe' -or -not $Wait -or -not $PassThru -or
        ($ArgumentList -join ' ') -ne '-i -h') { throw 'Unexpected vendor invocation' }
    $script:started++
    return [pscustomobject]@{ExitCode=$script:code}
}
function Get-AuthenticodeSignature($LiteralPath) {
    return [pscustomobject]@{Status=$script:signature; SignerCertificate=$true}
}
function Test-LjeqCableInstalled { return $script:present -or ($script:started -gt 0 -and $script:registered) }
function Assert-Rejected([scriptblock]$Action,[string]$Pattern) {
    try { $null = & $Action } catch { if ($_.Exception.Message -like $Pattern) { return }; throw }
    throw "Expected rejection $Pattern"
}
$started=0; $code=0; $signature='NotTrusted'; $present=$false; $registered=$true
Assert-Rejected { Invoke-LjeqCableVendor fixture.exe fixture $false } '*signature verification failed*'
$signature='Valid'
if ((Invoke-LjeqCableVendor fixture.exe fixture $true) -ne 0 -or $started) { throw 'VerifyOnly launched setup' }
$present=$true
if ((Invoke-LjeqCableVendor fixture.exe fixture $false) -ne 0 -or $started) { throw 'Reinstalled existing driver' }
$present=$false
if ((Invoke-LjeqCableVendor fixture.exe fixture $false) -ne 3010 -or $started -ne 1) { throw 'Missing restart notice' }
$started=0; $registered=$false
Assert-Rejected { Invoke-LjeqCableVendor fixture.exe fixture $false } '*service not found*'
$started=0; $code=1
Assert-Rejected { Invoke-LjeqCableVendor fixture.exe fixture $false } '*setup exit code*'
$root=Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $root
try {
    $archive=Join-Path $root 'invalid.zip'
    $dest=Join-Path $root 'vendor'
    [IO.File]::WriteAllBytes($archive,[byte[]]::new(1324680))
    Assert-Rejected { Expand-LjeqCable $archive $dest } 'Unexpected VB-CABLE package*'
    if (Test-Path -LiteralPath $dest) { throw 'Unverified package was extracted' }
} finally { Remove-Item -LiteralPath $root -Recurse -Force }
Write-Output 'OK: offline VB-CABLE dependency policy'
