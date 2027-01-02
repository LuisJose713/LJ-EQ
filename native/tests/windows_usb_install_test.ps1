# Exercise the actual transaction with an in-memory device and driver store.
# No process creation, PnP operations, registry writes or administrative access.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3
$path = (Resolve-Path (Join-Path $PSScriptRoot '..\windows\install-apo-package.ps1')).Path
$tokens = $null
$errors = $null
$tree = [System.Management.Automation.Language.Parser]::ParseFile($path,[ref]$tokens,[ref]$errors)
if ($errors.Count) { throw $errors[0].Message }
foreach ($name in @('Get-UsbBinding','Assert-UsbIdentity','Assert-UsbPlan','Confirm-UsbPair','Install-UsbPair','Undo-UsbPair')) {
    $definition = @($tree.FindAll({param($node)
        $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -ceq $name
    },$true))
    if ($definition.Count -ne 1) { throw "Missing tested function $name." }
    . ([scriptblock]::Create($definition[0].Extent.Text))
}
function Require([bool]$Condition,[string]$Label) {
    if (-not $Condition) { throw "USB transaction test failed ($Label)" }
}
function Reject([scriptblock]$Body,[string]$Fragment) {
    try { & $Body | Out-Null }
    catch {
        if ($_.Exception.Message -notlike "*$Fragment*") { throw }
        return
    }
    throw "Expected rejection ($Fragment)"
}
$ep = '{0.0.0.00000000}.{b8c38c31-ca07-4d16-b41c-ee17b7e97c90}'
$hw = 'USB\VID_1111&PID_2222&REV_0100&MI_03'
$id = 'USB\VID_1111&PID_2222&MI_03\fixture'
$valid = [pscustomobject]@{
    Schema='LJEQ-USB-1'; Endpoint=$ep; HardwareId=$hw; BaselineSha256=('1'*64)
    Baseline='C:\review\baseline.json'; TestedUnsignedDll='C:\review\test.dll'; BaseInfSha256=('8'*64)
    ComponentDirectory='C:\signed\component'; ExtensionDirectory='C:\signed\extension'
    UnsignedDllSha256=('2'*64); ComponentInfSha256=('3'*64); ExtensionInfSha256=('4'*64)
    SignedDllSha256=('5'*64); ComponentCatalogSha256=('6'*64); ExtensionCatalogSha256=('7'*64)
}
Assert-UsbPlan $valid
$invalid = $valid.PSObject.Copy()
$invalid.BaseInfSha256 = ''
Reject { Assert-UsbPlan $invalid } 'huella'
$invalid.BaseInfSha256 = $valid.BaseInfSha256
$invalid.ComponentCatalogSha256 = ''
Reject { Assert-UsbPlan $invalid } 'huella'
$invalid.ComponentCatalogSha256 = $valid.ComponentCatalogSha256
$invalid.SignedDllSha256 = $valid.UnsignedDllSha256
Reject { Assert-UsbPlan $invalid } 'firmada'
$invalid.HardwareId = 'USB\Class_01'
Reject { Assert-UsbPlan $invalid } 'exacta'
$identity = [pscustomobject]@{Endpoint=$ep; DriverInf='usbaudio2.inf'; MediaInstance=$id; HardwareIds=@($hw)}
$device = [pscustomobject]@{InstanceId=$id;Status='OK'}
Assert-UsbIdentity $identity $ep $hw @($device)
Reject { Assert-UsbIdentity $identity $ep $hw @() } 'interfaz USB'
Reject { Assert-UsbIdentity $identity $ep $hw @($device,$device) } 'interfaz USB'
Reject { Assert-UsbIdentity $identity $ep ($hw -replace '0100','0101') @($device) } 'interfaz USB'
$identity.DriverInf='oem1.inf'
Reject { Assert-UsbIdentity $identity $ep $hw @($device) } 'interfaz USB'
$row="LJEQ-USB-1|unused|$ep|48000|2"
Require ((Get-UsbBinding @($row) 0 $ep).Stage -ceq 'unused') 'strict machine record'
Reject { Get-UsbBinding @($row,$row) 0 $ep } 'Windows'
Reject { Get-UsbBinding @($row) 7 $ep } 'Windows'
Reject { Get-UsbBinding @($row) 0 'changed' } 'salida'
Reject { Get-UsbBinding @(($row -replace '48000','32000')) 0 $ep } 'formato'

function Reset-Fixture([string]$Problem='') {
    $script:f = @{
        Store=@{}; Events=[Collections.Generic.List[string]]::new(); Issue=$Problem
        Bindings=0; Baselines=0; Completed=0
    }
}
function Get-UsbPackages { return $script:f.Store.Clone() }
function Confirm-UsbTarget {
    if ($script:f.Issue -eq 'target' -and $script:f.Store.Count) { throw 'target changed' }
}
function Confirm-UsbBaseline {
    $script:f.Baselines++
    if ($script:f.Issue -eq 'baseline') { throw 'baseline changed' }
}
function Confirm-UsbComponent([string]$Published) {
    Require ($Published -ceq 'oem41.inf') 'published component'
    $script:f.Completed++
    if ($script:f.Issue -eq 'wrong-parent') { throw 'unexpected parent' }
}
function Read-UsbBinding {
    $script:f.Bindings++
    $stage = if ($script:f.Store.ContainsKey('Extension')) { 'isolated' } else { 'unused' }
    $mix = '48000|2'
    if ($script:f.Issue -eq 'mix' -and $script:f.Store.Count) { $mix='96000|2' }
    if ($script:f.Issue -eq 'no-effect' -and $script:f.Store.Count -eq 2) { $stage='unused' }
    return [pscustomobject]@{Stage=$stage;Mix=$mix}
}
function Start-Sleep([int]$Seconds) { Require ($Seconds -eq 2) 'rescan delay' }
function Invoke-UsbPnp([string]$Kind,[string]$Remove) {
    $state=$script:f
    if ($Remove) {
        $state.Events.Add("remove $Remove")
        Require ($state.Store[$Kind] -ceq $Remove) 'rollback target'
        if ($state.Issue -eq 'rollback-denied') { return 5 }
        $state.Store.Remove($Kind)
        return 0
    }
    $state.Events.Add("add $Kind")
    if ($Kind -eq 'Extension' -and $state.Issue -in @('extension-error','rollback-denied')) { return 5 }
    $state.Store[$Kind] = if ($Kind -eq 'Component') { 'oem41.inf' } else { 'oem42.inf' }
    if ($Kind -eq $state.Issue) { return 3010 }
    return 0
}
Reset-Fixture
Require ((Install-UsbPair $false) -ceq 'checked' -and $f.Events.Count -eq 0) 'dry run'
Require ((Install-UsbPair $true) -ceq 'registered') 'first install'
Require (($f.Events -join ',') -ceq 'add Component,add Extension') 'component first'
Require ((Install-UsbPair $true) -ceq 'already-present' -and $f.Events.Count -eq 2) 'no duplicate'
Reset-Fixture 'baseline'
Reject { Install-UsbPair $true } 'baseline changed'
Require ($f.Events.Count -eq 0) 'refuse drift'
Reset-Fixture 'mix'
Reject { Install-UsbPair $true } 'Cambio la salida'
Require (($f.Events -join ',') -ceq 'add Component,remove oem41.inf') 'rollback on format change'
Reset-Fixture 'extension-error'
Reject { Install-UsbPair $true } 'PnPUtil'
Require ($f.Store.Count -eq 0 -and $f.Baselines -ge 3) 'rollback on partial failure'
Reset-Fixture 'rollback-denied'
Reject { Install-UsbPair $true } 'Reversion pendiente'
Require ($f.Store.Count -eq 1 -and $f.Events.Count -eq 3) 'no forced removal'
Reset-Fixture 'target'
Reject { Install-UsbPair $true } 'Reversion pendiente'
Require ($f.Events.Count -eq 1) 'never uninstall on an ambiguous device'
foreach ($case in @('no-effect','wrong-parent')) {
    Reset-Fixture $case
    Reject { Install-UsbPair $true } 'Se retiraron'
    Require (($f.Events -join ',') -ceq 'add Component,add Extension,remove oem42.inf,remove oem41.inf') 'reverse order'
}
Reset-Fixture 'Component'
Require ((Install-UsbPair $true) -ceq 'restart-required' -and $f.Store.Count -eq 1) 'reboot pending'
$f.Issue='no-effect'
Reject { Install-UsbPair $true } 'Se retiraron'
Require ($f.Store.Count -eq 1 -and $f.Store.Component -ceq 'oem41.inf') 'preserve previously staged component'
$f.Issue='Extension'
Require ((Install-UsbPair $true) -ceq 'restart-required' -and $f.Store.Count -eq 2) 'extension pending'
Require ((Install-UsbPair $true) -ceq 'already-present') 'resume after reboot'
Write-Output 'OK: signed USB deployment transaction, simulated PnP only'
