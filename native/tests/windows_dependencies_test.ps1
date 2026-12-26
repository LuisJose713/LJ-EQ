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

# Inspect the argument builder in isolation. Do not execute the signing
# entry point, open a certificate store, or contact a timestamp authority.
$tokens=$null
$parseErrors=$null
$signScript=(Get-Item -LiteralPath (Join-Path $PSScriptRoot '../../Firmar-envio-APO.ps1')).FullName
$ast=[System.Management.Automation.Language.Parser]::ParseFile($signScript,[ref]$tokens,[ref]$parseErrors)
if ($parseErrors.Count) { throw 'Invalid CAB signing entry point' }
$functionNodes=@($ast.FindAll({
    param($node)
    $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
        $node.Name -eq 'Get-ApoCabSigningPlan'
},$false))
if ($functionNodes.Count -ne 1) { throw 'Missing CAB signing argument builder' }
. ([scriptblock]::Create($functionNodes[0].Extent.Text))
$pin='A'*40
$plain=Get-ApoCabSigningPlan $pin $null
if ($plain.Service -or ($plain.Sign -join ' ') -cne "sign /s My /sha1 $pin /fd SHA256" -or
    ($plain.Verify -join ' ') -cne 'verify /pa /v') { throw 'Unexpected timestamp or signing options' }
$endpoint='https://tsa.example.invalid/stamp'
$stamped=Get-ApoCabSigningPlan $pin $endpoint
if ($stamped.Service -cne $endpoint -or
    ($stamped.Sign -join ' ') -cne "sign /s My /sha1 $pin /fd SHA256 /tr $endpoint /td SHA256" -or
    ($stamped.Verify -join ' ') -cne 'verify /pa /v /tw') { throw 'Missing timestamp verification' }
foreach ($bad in @('relative','file:///stamp','https://user@tsa.example.invalid/stamp',
                   'https://tsa.example.invalid/stamp?x=1','https://tsa.example.invalid/stamp#x',
                   'https://tsa.example.invalid/stamp /td SHA1')) {
    Assert-Rejected { Get-ApoCabSigningPlan $pin $bad } 'Invalid timestamp service URL.'
}
Write-Output 'OK: offline CAB signing and timestamp options'
