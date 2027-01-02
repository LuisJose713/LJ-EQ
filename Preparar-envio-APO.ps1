# Developer-only preparation of a fresh unsigned Microsoft submission.
# No private certificate creation, trust changes, upload or installation.
[CmdletBinding()]
param(
    [string]$InfVerif,
    [string]$Inf2Cat,
    [switch]$InstallMissingTools
)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -eq 'true' -or $env:CI -eq 'true') { throw 'Run only on the owner development PC.' }
# Reuse the same pinned SDK/WDK trust rules as the existing lab builder.
# Discovery is read-only by default. Provision missing tools only by request.
. (Join-Path $PSScriptRoot 'native\windows\ensure-wdk-tools.ps1')
function Resolve-SubmissionTools([string]$InfVerif,[string]$Inf2Cat,[bool]$InstallMissingTools) {
    if ([bool]$InfVerif -ne [bool]$Inf2Cat) { throw 'Provide both tool paths or neither.' }
    if ($InstallMissingTools -and $InfVerif) { throw 'Choose explicit paths or automatic provisioning, not both.' }
    if (-not $InfVerif) {
        if ($InstallMissingTools) {
            $state = Ensure-LjeqKitTools
            $InfVerif = $state.InfVerif
            $Inf2Cat = $state.Inf2Cat
        } else {
            $InfVerif = Find-LjeqKitTool 'infverif.exe'
            $Inf2Cat = Find-LjeqKitTool 'inf2cat.exe'
        }
    }
    foreach ($tool in @(@{Path=$InfVerif;Name='infverif.exe'},@{Path=$Inf2Cat;Name='inf2cat.exe'})) {
        if (-not $tool.Path) { throw "Missing verified tool: $($tool.Name). Use -InstallMissingTools only on the developer PC." }
        $item = Get-Item -LiteralPath $tool.Path
        if ($item.PSIsContainer -or $item.Name -ine $tool.Name -or
            ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            -not (Test-LjeqInstalledTool $item.FullName $true)) {
            throw "Untrusted or incompatible tool: $($tool.Name)"
        }
        if ($tool.Name -eq 'infverif.exe') { $InfVerif = $item.FullName }
        else { $Inf2Cat = $item.FullName }
    }
    return [pscustomobject]@{InfVerif=$InfVerif;Inf2Cat=$Inf2Cat}
}
$tools = Resolve-SubmissionTools $InfVerif $Inf2Cat ([bool]$InstallMissingTools)
$InfVerif = $tools.InfVerif
$Inf2Cat = $tools.Inf2Cat
function Get-CleanRevision {
    $revision = (& git -C $PSScriptRoot rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $revision -notmatch '^(?:[0-9a-f]{40}|[0-9a-f]{64})$') { throw 'Cannot identify source revision.' }
    $changes = @(& git -C $PSScriptRoot status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'Tracked source is not clean.' }
    return $revision
}
$revision = Get-CleanRevision
& (Join-Path $PSScriptRoot 'Validar-apo-propio.ps1')
if ((Get-CleanRevision) -cne $revision) { throw 'Source changed during tests.' }
$build = Join-Path $PSScriptRoot 'native-apo-local-build\Release'
$dll = Join-Path $build 'ljeq_apo_com_trial.dll'
$pdb = Join-Path $build 'ljeq_apo_com_trial.pdb'
$dllHash = (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
$pdbHash = (Get-FileHash -LiteralPath $pdb -Algorithm SHA256).Hash
function Assert-TestedBuild {
    if ((Get-CleanRevision) -cne $revision -or
        (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash -ine $dllHash -or
        (Get-FileHash -LiteralPath $pdb -Algorithm SHA256).Hash -ine $pdbHash) { throw 'Tested inputs changed.' }
}
$root = New-Item -ItemType Directory -Path (Join-Path $env:LOCALAPPDATA ('LJ-EQ Studio\SubmissionReview\' + [guid]::NewGuid().ToString('N'))) -Force
$component = Join-Path $root.FullName 'component'
$submission = Join-Path $root.FullName 'submission'
Assert-TestedBuild
& (Join-Path $PSScriptRoot 'native\windows\build-apo-package.ps1') -ApoDll $dll -OutputDirectory $component -InfVerif $InfVerif -Inf2Cat $Inf2Cat
Assert-TestedBuild
if ((Get-FileHash -LiteralPath (Join-Path $component 'ljeq_apo_com_trial.dll') -Algorithm SHA256).Hash -ine $dllHash) {
    throw 'Component DLL differs from tested unsigned binary.'
}
$infHash = (Get-FileHash -LiteralPath (Join-Path $component 'LJEQ-ApoComponent.inf') -Algorithm SHA256).Hash
$catHash = (Get-FileHash -LiteralPath (Join-Path $component 'LJEQ-ApoComponent.cat') -Algorithm SHA256).Hash
& (Join-Path $PSScriptRoot 'native\windows\prepare-apo-submission.ps1') -PackageDirectory $component -SymbolsFile $pdb -OutputDirectory $submission -ExpectedInfSha256 $infHash -ExpectedCatalogSha256 $catHash -ExpectedDllSha256 $dllHash -ExpectedPdbSha256 $pdbHash
Assert-TestedBuild
$cab = Join-Path $submission 'LJEQ-APO-submission.cab'
$cabHash = (Get-FileHash -LiteralPath $cab -Algorithm SHA256).Hash
@('UNSIGNED SUBMISSION REVIEW ONLY - NOT INSTALLABLE',
  "Source SHA: $revision",
  "Tested DLL SHA256: $dllHash",
  "PDB SHA256: $pdbHash",
  "INF SHA256: $infHash",
  "CAT SHA256: $catHash",
  "Unsigned CAB SHA256: $cabHash",
  'Review and independently retain this evidence before any authorized EV signing.',
  'Returned Microsoft files require separate review and new independently retained hashes.',
  'No signing, upload, driver installation or deployment approval.') |
    Set-Content -LiteralPath (Join-Path $root.FullName 'STATUS.txt') -Encoding UTF8
Write-Output "Submission review: $($root.FullName)"
Write-Output "Unsigned CAB: $cab"
