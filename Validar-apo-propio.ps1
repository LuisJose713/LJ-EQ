# Local native APO laboratory build. Does not build Studio's installer.
# No COM registration, PnP install, certificate changes or endpoint writes.
[CmdletBinding()]
param(
    [string]$InfVerif,
    [string]$Inf2Cat,
    [switch]$ValidateInfOnly
)
$ErrorActionPreference = 'Stop'
if ($Inf2Cat -and (-not $InfVerif -or $ValidateInfOnly)) {
    throw 'Supply both trusted WDK tools for catalog generation, without -ValidateInfOnly.'
}
if ($ValidateInfOnly -and -not $InfVerif) { throw 'Supply the path to the installed Microsoft InfVerif.exe.' }
if ($InfVerif -and -not $ValidateInfOnly -and -not $Inf2Cat) {
    throw 'Supply -Inf2Cat for catalog generation, or explicitly use -ValidateInfOnly.'
}
function Invoke-Checked([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command failed (exit $LASTEXITCODE)." }
}
Push-Location -LiteralPath $PSScriptRoot
try {
    $build = Join-Path $PSScriptRoot 'native-apo-local-build'
    Invoke-Checked 'cmake' @('-S','native','-B',$build,'-A','x64',
        '-DBUILD_TESTING=ON',
        '-DLJEQ_WINDOWS_EDITOR_PREVIEW=OFF',
        '-DLJEQ_WINDOWS_INSTALLER_CANDIDATE=OFF',
        '-DLJEQ_WINDOWS_APO_COM_TRIAL=ON',
        '-DLJEQ_WINDOWS_APO_RESIDENT_ENGINE=ON',
        '-DLJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE=ON')
    Invoke-Checked 'cmake' @('--build',$build,'--config','Release','--parallel','--target',
        'ljeq_apo_com_trial','ljeq_apo_com_smoke','ljeq_apo_pcm_smoke','ljeq_apo_property_test','ljeq_apo_preflight','ljeq_native_profile_test')
    $dll = (Resolve-Path -LiteralPath (Join-Path $build 'Release\ljeq_apo_com_trial.dll')).Path
    $symbols = Get-Item -LiteralPath (Join-Path $build 'Release\ljeq_apo_com_trial.pdb')
    if ($symbols.PSIsContainer -or ($symbols.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $symbols.Length -le 0) {
        throw 'Expected private Release APO symbols.'
    }
    # Pin exact binaries before the tests, not only after they complete.
    $tested = @{}
    foreach ($file in @($dll,$symbols.FullName)) {
        $tested[$file] = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
    }
    function Assert-TestedFiles {
        foreach ($file in $tested.Keys) {
            if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ine $tested[$file]) {
                throw "Tested APO artifact changed: $file"
            }
        }
    }
    Invoke-Checked 'ctest' @('--test-dir',$build,'-C','Release','-R','^(windows_apo_(com_smoke|property)|native_apo_profile)$','--output-on-failure','--no-tests=error')
    Assert-TestedFiles
    Invoke-Checked (Join-Path $build 'Release\ljeq_apo_pcm_smoke.exe') @($dll,'--resident-lab')
    Assert-TestedFiles
    Get-FileHash -LiteralPath @($dll,$symbols.FullName) -Algorithm SHA256 | Format-Table -AutoSize
    Write-Output 'Local native COM and PCM tests passed. No audio endpoint was modified.'
    if ($InfVerif) {
        $output = Join-Path $build ('apo-lab-' + [Guid]::NewGuid().ToString('N'))
        $argsForPackage = @{
            ApoDll = $dll
            OutputDirectory = $output
            InfVerif = $InfVerif
        }
        if ($ValidateInfOnly) { $argsForPackage.ValidateInfOnly = $true }
        else { $argsForPackage.Inf2Cat = $Inf2Cat }
        & (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') @argsForPackage
        Assert-TestedFiles
        if ((Get-FileHash -LiteralPath (Join-Path $output 'ljeq_apo_com_trial.dll') -Algorithm SHA256).Hash -ine $tested[$dll]) {
            throw 'Packaged DLL differs from the tested binary.'
        }
        Write-Output "Lab output: $output"
    }
    Write-Output 'LAB ONLY: not signed, not installed, not proof of physical playback or full code residency.'
} finally {
    Pop-Location
}
