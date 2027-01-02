# First installation of an independently signed Windows 11 USB pair.
# This script stays in the caller's session. Only PnPUtil may request UAC.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)][string]$Plan,
    [switch]$Apply
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3

function Read-UsbJson([string]$Path,[int]$Limit) {
    $item = Get-Item -LiteralPath $Path -Force
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $item.Length -le 0 -or $item.Length -gt $Limit) { throw 'Documento USB fuera de limites.' }
    return (Get-Content -LiteralPath $item.FullName -Raw -Encoding UTF8 | ConvertFrom-Json)
}
function Assert-UsbPlan($PlanData) {
    foreach ($field in @('Schema','Endpoint','HardwareId','Baseline','TestedUnsignedDll','ComponentDirectory','ExtensionDirectory')) {
        if ($PlanData.$field -isnot [string] -or [string]::IsNullOrWhiteSpace($PlanData.$field)) {
            throw "Campo de revision USB no valido ($field)."
        }
    }
    if ($PlanData.Schema -cne 'LJEQ-USB-1' -or
        $PlanData.Endpoint -notmatch '\A\{0\.0\.0\.00000000\}\.\{[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\}\z' -or
        $PlanData.HardwareId -notmatch '\AUSB\\VID_[0-9A-F]{4}&PID_[0-9A-F]{4}&REV_[0-9A-F]{4}&MI_[0-9A-F]{2}\z') {
        throw 'Se necesita la revision exacta de USB Audio 2.0 y de la salida de reproduccion.'
    }
    foreach ($field in @('BaselineSha256','BaseInfSha256','UnsignedDllSha256','ComponentInfSha256','ExtensionInfSha256',
            'SignedDllSha256','ComponentCatalogSha256','ExtensionCatalogSha256')) {
        $digest = $PlanData.$field
        if ($digest -isnot [string] -or $digest -notmatch '\A[0-9a-f]{64}\z') {
            throw "Falta la huella independiente de $field. El paquete privado o sin firmar no se puede instalar."
        }
    }
    if ($PlanData.SignedDllSha256 -ieq $PlanData.UnsignedDllSha256) { throw 'La DLL no ha sido firmada.' }
}
function Get-UsbBinding([string[]]$Lines,[int]$Code,[string]$Endpoint) {
    if ($Code -ne 0 -or $Lines.Count -ne 1 -or
        $Lines[0] -notmatch '\ALJEQ-USB-1\|(unused|isolated)\|([^|]+)\|([0-9]{5,6})\|([12])\z') {
        throw 'Windows no confirma una salida USB aislada. Revisa la topologia, los efectos, la proteccion y el acceso al perfil.'
    }
    if ($Matches[2] -ine $Endpoint -or [int]$Matches[3] -lt 44100 -or [int]$Matches[3] -gt 192000) {
        throw 'La salida o el formato no coincide con la revision.'
    }
    return [pscustomobject]@{Stage=$Matches[1]; Mix=$Matches[3]+'|'+$Matches[4]}
}
function Read-UsbBinding {
    $rows = @(& $probe --usb-state)
    return Get-UsbBinding $rows $LASTEXITCODE $planData.Endpoint
}
function Assert-UsbIdentity($Identity,[string]$Endpoint,[string]$Hardware,[object[]]$Present) {
    $prefix = ($Hardware -replace '&REV_[0-9A-F]{4}','') + '\'
    if ($Identity.Endpoint -ine $Endpoint -or $Identity.DriverInf -ine 'usbaudio2.inf' -or
        @($Identity.HardwareIds | Where-Object { $_ -ieq $Hardware }).Count -ne 1 -or
        -not $Identity.MediaInstance.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase) -or
        $Present.Count -ne 1 -or $Present[0].InstanceId -ine $Identity.MediaInstance -or
        $Present[0].Status -ine 'OK') { throw 'La interfaz USB no es unica, cambio o dejo de estar disponible.' }
}
function Read-UsbDeviceProperty([string]$Id,[string]$Key) {
    $items = @(Get-PnpDeviceProperty -InstanceId $Id -KeyName $Key -ErrorAction Stop)
    if ($items.Count -ne 1 -or $items[0].KeyName -ine $Key -or $null -eq $items[0].Data) {
        throw "Propiedad PnP no verificable ($Key)."
    }
    return ,$items[0].Data
}
function Confirm-UsbTarget {
    # PnPUtil installs on all matching devices. Refuse multiple matches,
    # including a second instance of the same product on a different port.
    if ((Get-FileHash -LiteralPath (Join-Path $infRoot 'usbaudio2.inf') -Algorithm SHA256).Hash -ine $planData.BaseInfSha256) {
        throw 'El controlador base no coincide con el INF firmado que se reviso.'
    }
    $hardware = $planData.HardwareId
    $prefix = ($hardware -replace '&REV_[0-9A-F]{4}','') + '\'
    $targets = @(Get-PnpDevice -PresentOnly -Class MEDIA -ErrorAction Stop | Where-Object {
        $_.InstanceId.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase) -and
        (Read-UsbDeviceProperty $_.InstanceId 'DEVPKEY_Device_HardwareIds') -icontains $hardware
    })
    Assert-UsbIdentity $identity $planData.Endpoint $hardware $targets
    $id = $targets[0].InstanceId
    foreach ($entry in @(
        @{Key='DEVPKEY_Device_DriverInfPath'; Expected=$identity.DriverInf},
        @{Key='DEVPKEY_Device_DriverInfSection'; Expected=$identity.DriverSection},
        @{Key='DEVPKEY_Device_DriverVersion'; Expected=$identity.DriverVersion}
    )) {
        if ((Read-UsbDeviceProperty $id $entry.Key) -ine $entry.Expected) { throw 'Cambio el controlador USB.' }
    }
    $software = 'SWD\MMDEVAPI\' + $planData.Endpoint
    if ((Read-UsbDeviceProperty $software 'DEVPKEY_Device_Parent') -ine $id) {
        throw 'La salida no es hija directa de la interfaz USB revisada.'
    }
}
function Confirm-UsbBaseline {
    $parameters = @{Endpoint=$planData.Endpoint; CompareWith=$planData.Baseline; ExpectedSha256=$planData.BaselineSha256}
    & (Join-Path $PSScriptRoot 'review-apo-rollback.ps1') @parameters | Out-Host
}
function Confirm-UsbStoreBytes([string]$Inf,[string]$Kind) {
    # The same INF can be returned with a differently signed binary. Match
    # all members in DriverStore before accepting an existing publication.
    if (-not ('Ljeq.Setup' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
namespace Ljeq {
    public static class Setup {
        [DllImport("setupapi.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        public static extern bool SetupGetInfDriverStoreLocation(string file,
            IntPtr platform, string locale, StringBuilder target, uint capacity, out uint needed);
    }
}
'@
    }
    $location = [Text.StringBuilder]::new(32768)
    [uint32]$needed = 0
    if (-not [Ljeq.Setup]::SetupGetInfDriverStoreLocation($Inf,[IntPtr]::Zero,$null,$location,32768,[ref]$needed)) {
        throw 'No se pudo ubicar el paquete en DriverStore.'
    }
    $folder = [IO.Path]::GetDirectoryName($location.ToString())
    foreach ($entry in $pins[$Kind].GetEnumerator()) {
        $file = Get-Item -LiteralPath (Join-Path $folder $entry.Key) -Force
        if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash -ine $entry.Value) {
            throw 'El paquete de DriverStore no coincide con la copia firmada revisada.'
        }
    }
}
function Get-UsbPackages {
    # Do not parse localized PnPUtil output or guess an OEM index. Reject
    # upgrades and any other version of our class or extension.
    $published = @{}
    foreach ($f in (Get-ChildItem -LiteralPath $infRoot -File -Filter 'oem*.inf' -Force)) {
        if ($f.Name -notmatch '\Aoem[0-9]+\.inf\z') { continue }
        $body = [IO.File]::ReadAllText($f.FullName)
        if ($body -notmatch 'VEN_LJEQ&CID_LAB_APO|6B768F77-836F-4BDF-A9CC-BA2653B12D6F|4e3b829f-02fa-4b9d-b8e3-546623f1f96c') { continue }
        $hash = (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash
        if ($hash -ieq $planData.ComponentInfSha256) { $kind = 'Component' }
        elseif ($hash -ieq $planData.ExtensionInfSha256) { $kind = 'Extension' }
        else { throw 'Hay otra version de LJ-EQ en Windows. No se reemplazara.' }
        if ($published.ContainsKey($kind)) { throw 'Paquetes LJ-EQ duplicados. No se cambiaran.' }
        Confirm-UsbStoreBytes $f.FullName $kind
        $published[$kind] = $f.Name
    }
    return $published
}
function Confirm-UsbComponent([string]$Published) {
    $children = @(Get-PnpDevice -PresentOnly -Class AudioProcessingObject -ErrorAction Stop | Where-Object {
        (Read-UsbDeviceProperty $_.InstanceId 'DEVPKEY_Device_DriverInfPath') -ieq $Published
    })
    if ($children.Count -ne 1 -or $children[0].Status -ine 'OK' -or
        (Read-UsbDeviceProperty $children[0].InstanceId 'DEVPKEY_Device_Parent') -ine $identity.MediaInstance) {
        throw 'El componente APO no pertenece exclusivamente al dispositivo revisado.'
    }
}
function Confirm-UsbPair([hashtable]$Owned,[string]$Mix) {
    Confirm-UsbTarget
    $installed = Get-UsbPackages
    if ($installed.Count -ne 2 -or $installed.Component -ine $Owned.Component -or
        $installed.Extension -ine $Owned.Extension) { throw 'Cambio el par de paquetes registrado.' }
    Confirm-UsbComponent $installed.Component
    $current = Read-UsbBinding
    if ($current.Stage -cne 'isolated' -or $current.Mix -cne $Mix) {
        throw 'Windows aun no confirma un unico efecto EQ habilitado y el perfil CAPX en la misma salida.'
    }
}
function Invoke-UsbPnp([string]$Kind,[string]$Remove) {
    if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'Prohibido ejecutar PnPUtil en CI.' }
    if ($Kind -notin @('Component','Extension')) { throw 'Paquete inesperado.' }
    if ($Remove) {
        if ($Remove -notmatch '\Aoem[0-9]+\.inf\z') { throw 'INF publicado no valido.' }
        $arguments = '/delete-driver ' + $Remove
        if ($Kind -eq 'Extension') { $arguments += ' /uninstall' }
    } else {
        $arguments = '/add-driver "' + $sourceInf[$Kind] + '"'
        if ($Kind -eq 'Extension') { $arguments += ' /install' }
    }
    $process = Start-Process -FilePath $pnp -ArgumentList $arguments -Verb RunAs -PassThru -Wait -ErrorAction Stop
    return $process.ExitCode
}
function Undo-UsbPair([hashtable]$Owned,[hashtable]$Prior) {
    # Never remove a pre-existing INF, a different version or a device driver
    # by hardware ID. Stop at the first ambiguity rather than forcing removal.
    foreach ($kind in @('Extension','Component')) {
        if (-not $Owned.ContainsKey($kind)) { continue }
        Confirm-UsbTarget
        $current = Get-UsbPackages
        if ($current.Count -ne ($Prior.Count+$Owned.Count) -or $current[$kind] -ine $Owned[$kind]) {
            throw 'Cambio el inventario durante la reversion.'
        }
        foreach ($key in $Prior.Keys) {
            if ($current[$key] -ine $Prior[$key]) { throw 'Cambio el componente preexistente.' }
        }
        foreach ($key in $Owned.Keys) {
            if ($current[$key] -ine $Owned[$key]) { throw 'Cambio el INF publicado.' }
        }
        $result = Invoke-UsbPnp $kind $Owned[$kind]
        if ($result -ne 0) { throw "Reversion incompleta ($result). No se forzara la eliminacion." }
        $Owned.Remove($kind)
    }
    $final = Get-UsbPackages
    if ($final.Count -ne $Prior.Count -or ($Prior.Count -and $final.Component -ine $Prior.Component)) {
        throw 'Windows conserva paquetes pendientes de revision.'
    }
    Confirm-UsbBaseline
}
function Install-UsbPair([bool]$Change) {
    $initial = Read-UsbBinding
    Confirm-UsbTarget
    $existing = Get-UsbPackages
    if ($initial.Stage -ceq 'isolated') {
        Confirm-UsbPair $existing $initial.Mix
        return 'already-present'
    }
    # A staged, identical component may remain after a restart. It is
    # reusable, but never belongs to this transaction for rollback.
    if ($existing.ContainsKey('Extension') -or $initial.Stage -cne 'unused') { throw 'Hay una instalacion parcial o un efecto previo.' }
    Confirm-UsbBaseline
    if (-not $Change) { return 'checked' }
    $owned = @{}
    try {
        $expected = $existing.Clone()
        foreach ($kind in @('Component','Extension')) {
            if ($existing.ContainsKey($kind)) { continue }
            Confirm-UsbTarget
            Confirm-UsbBaseline
            $before = Get-UsbPackages
            if ($before.Count -ne $expected.Count -or ($expected.Count -and $before.Component -ine $expected.Component)) {
                throw 'Cambio el inventario de Windows antes de instalar.'
            }
            $now = Read-UsbBinding
            if ($now.Stage -cne 'unused' -or $now.Mix -cne $initial.Mix) { throw 'Cambio la salida antes de instalar.' }
            $exitCode = Invoke-UsbPnp $kind ''
            if ($exitCode -notin @(0,3010)) { throw "PnPUtil no completo $kind (codigo $exitCode)." }
            $after = Get-UsbPackages
            if (-not $after.ContainsKey($kind) -or $after.Count -ne ($expected.Count+1) -or
                ($expected.Count -and $after.Component -ine $expected.Component)) { throw 'No se pudo atribuir el nuevo INF a esta operacion.' }
            $owned[$kind] = $after[$kind]
            $expected[$kind] = $after[$kind]
            Write-Host "LJ-EQ $kind -> $($owned[$kind])"
            if ($exitCode -eq 3010) { return 'restart-required' }
        }
        for ($retry=0; $retry -lt 6; $retry++) {
            try { Confirm-UsbPair $expected $initial.Mix; return 'registered' }
            catch { if ($retry -eq 5) { throw }; Start-Sleep -Seconds 2 }
        }
    } catch {
        $failure = $_.Exception.Message
        if ($owned.Count) {
            try { Undo-UsbPair $owned $existing }
            catch { throw "$failure Reversion pendiente. $($_.Exception.Message)" }
            throw "$failure Se retiraron los paquetes agregados y se comprobo la configuracion FX inicial."
        }
        throw
    }
}
function Resolve-UsbFolder([string]$Path) {
    if ($Path -notmatch '\A[A-Za-z]:\\' -or $Path -match '["*?\r\n]') { throw 'Se necesita una carpeta local absoluta.' }
    $item = Get-Item -LiteralPath $Path -Force
    if (-not $item.PSIsContainer -or [IO.DriveInfo]::new($item.Root.Name).DriveType -ne [IO.DriveType]::Fixed) {
        throw 'Los paquetes deben residir en una unidad local fija.'
    }
    for ($dir=$item; $null -ne $dir; $dir=$dir.Parent) {
        if ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'No se permiten enlaces al paquete.' }
    }
    return $item.FullName
}
if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true' -or -not [Environment]::Is64BitProcess -or
    [Environment]::OSVersion.Version.Build -lt 22621 -or $env:PROCESSOR_ARCHITECTURE -ine 'AMD64') {
    throw 'Solo se admite Windows 11 x64 local desde la compilacion 22621.'
}
$planData = Read-UsbJson $Plan 32768
Assert-UsbPlan $planData
$component = Resolve-UsbFolder $planData.ComponentDirectory
$extension = Resolve-UsbFolder $planData.ExtensionDirectory
$probe = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '..\..\native-installer-build\Release\ljeq_apo_preflight.exe')).FullName
$identity = (Read-UsbJson $planData.Baseline 4194304).Identity
$pnp = Join-Path ([Environment]::SystemDirectory) 'pnputil.exe'
$infRoot = Join-Path ([Environment]::GetFolderPath('Windows')) 'INF'
. (Join-Path $PSScriptRoot 'ensure-wdk-tools.ps1')
if (-not (Test-LjeqMicrosoftExecutable $pnp)) { throw 'PnPUtil de Windows no verificable.' }
$sourceInf = @{
    Component=Join-Path $component 'LJEQ-ApoComponent.inf'
    Extension=Join-Path $extension 'LJEQ-UsbRenderExtension.inf'
}
$pins = @{
    Component=@{'LJEQ-ApoComponent.inf'=$planData.ComponentInfSha256;
                'LJEQ-ApoComponent.cat'=$planData.ComponentCatalogSha256;
                'ljeq_apo_com_trial.dll'=$planData.SignedDllSha256}
    Extension=@{'LJEQ-UsbRenderExtension.inf'=$planData.ExtensionInfSha256;
                'LJEQ-UsbRenderExtension.cat'=$planData.ExtensionCatalogSha256}
}
$parameters = @{
    PackageDirectory=$component; UsbExtensionDirectory=$extension
    SignTool=Find-LjeqKitTool 'signtool.exe'
    InfVerif=Find-LjeqKitTool 'infverif.exe'
    TestedUnsignedDll=$planData.TestedUnsignedDll
    ExpectedUnsignedDllSha256=$planData.UnsignedDllSha256
    ExpectedInfSha256=$planData.ComponentInfSha256
    ExpectedCatalogSha256=$planData.ComponentCatalogSha256
    ExpectedDllSha256=$planData.SignedDllSha256
    ExpectedUsbHardwareId=$planData.HardwareId
    ExpectedUsbInfSha256=$planData.ExtensionInfSha256
    ExpectedUsbCatalogSha256=$planData.ExtensionCatalogSha256
}
# Retain read-only handles while checking the signatures and staging. Neither
# an editor-only install nor a private signing run enters this path.
$locks = [Collections.Generic.List[IO.FileStream]]::new()
try {
    foreach ($kind in $pins.Keys) {
        $folder = [IO.Path]::GetDirectoryName($sourceInf[$kind])
        foreach ($entry in $pins[$kind].GetEnumerator()) {
            $item = Get-Item -LiteralPath (Join-Path $folder $entry.Key) -Force
            if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                $item.Length -le 0 -or $item.Length -gt 52428800) { throw 'Archivo de paquete no valido.' }
            $locks.Add([IO.File]::Open($item.FullName,'Open','Read','Read'))
            if ($item.Extension -ine '.inf' -and -not (Test-LjeqMicrosoftExecutable $item.FullName)) {
                throw 'Se requieren las firmas de Microsoft en los dos catalogos y la DLL. La firma privada no se acepta.'
            }
        }
    }
    & (Join-Path $PSScriptRoot 'verify-apo-package.ps1') @parameters | Out-Host
    $change = $Apply -and $PSCmdlet.ShouldProcess($planData.HardwareId,'Registrar el APO de LJ-EQ y su extension USB con PnPUtil')
    $state = Install-UsbPair $change
} finally {
    foreach ($file in $locks) { $file.Dispose() }
}
switch ($state) {
    'checked' { Write-Output 'Comprobacion correcta. No se instalaron controladores.' }
    'restart-required' {
        Write-Warning 'Windows requiere reiniciar. No se reinicia automaticamente. Repite la comprobacion despues del reinicio.'
        exit 3010
    }
    'registered' { Write-Output 'Par USB registrado. Windows informa de un EQ activo y acceso al perfil. Falta comprobar el audio fisico.' }
    'already-present' { Write-Output 'Par USB ya presente y verificado. Sin reinstalacion. Audio fisico pendiente de comprobar.' }
    default { throw 'Resultado USB desconocido.' }
}
