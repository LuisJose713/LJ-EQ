# Developer-only release gate. Never installs or signs a package.
# Requires trusted SDK/WDK tools and an explicit, reviewed package directory.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PackageDirectory,
    [Parameter(Mandatory)][string]$SignTool,
    [Parameter(Mandatory)][string]$InfVerif
)
$ErrorActionPreference = 'Stop'
$root = Get-Item -LiteralPath $PackageDirectory
if (-not $root.PSIsContainer -or ($root.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Expected an ordinary package directory.'
}
function ToolPath([string]$path, [string]$name) {
    $item = Get-Item -LiteralPath $path
    if ($item.PSIsContainer -or $item.Name -ine $name -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Invalid tool: $name" }
    $sig = Get-AuthenticodeSignature -FilePath $item.FullName
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch '(?:^|,\s*)O=Microsoft Corporation(?:,|$)') {
        throw "Tool signature not trusted: $name"
    }
    return $item.FullName
}
$sign = ToolPath $SignTool 'signtool.exe'
$verify = ToolPath $InfVerif 'infverif.exe'
# Restrict the lab input to a flat, isolated single-INF package; do not
# traverse links or silently ignore unsigned payloads or unexpected files.
$files = @(Get-ChildItem -LiteralPath $root.FullName -Force)
if ($files.Count -gt 64 -or $files.Count -lt 3) { throw 'Unexpected package size.' }
foreach ($f in $files) {
    if ($f.PSIsContainer -or ($f.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $f.Extension -notin @('.inf','.cat','.dll')) { throw "Unexpected package entry: $($f.Name)" }
}
$inf = @($files | Where-Object Extension -eq '.inf')
$cat = @($files | Where-Object Extension -eq '.cat')
$dll = @($files | Where-Object Extension -eq '.dll')
if ($inf.Count -ne 1 -or $cat.Count -ne 1 -or $dll.Count -ne 1 -or
    $dll[0].Name -ine 'ljeq_apo_com_trial.dll') { throw 'Expected one native APO DLL, INF and catalog.' }
# Use only an unambiguous literal CatalogFile in [Version].
# Decorated/macro/multiple catalog directives need a separate reviewed gate.
$version = $false; $catalog = @()
foreach ($line in Get-Content -LiteralPath $inf[0].FullName) {
    $line = ($line -split ';',2)[0].Trim()
    if ($line -match '^\[([^\]]+)\]$') { $version = $Matches[1] -ieq 'Version'; continue }
    if ($version -and $line -match '^CatalogFile(?:\.[^=]+)?\s*=') {
        if ($line -notmatch '^CatalogFile\s*=\s*([A-Za-z0-9_.-]+\.cat)$') { throw 'Ambiguous catalog directive.' }
        $catalog += $Matches[1]
    }
}
if ($catalog.Count -ne 1 -or $catalog[0] -ine $cat[0].Name) { throw 'Catalog mismatch.' }
& $verify /w $inf[0].FullName
if ($LASTEXITCODE -ne 0) { throw "InfVerif failed: $LASTEXITCODE" }
& $sign verify /kp /v $cat[0].FullName
if ($LASTEXITCODE -ne 0) { throw "Catalog verification failed: $LASTEXITCODE" }
foreach ($f in @($inf[0], $dll[0])) {
    & $sign verify /kp /v /c $cat[0].FullName $f.FullName
    if ($LASTEXITCODE -ne 0) { throw "Catalog member verification failed: $($f.Name)" }
}
$files | ForEach-Object { Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256 } | Format-Table -AutoSize
Write-Output 'Package syntax and catalog checks passed for this narrow package layout.'
Write-Output 'NOT deployment approval: OEM compatibility, Microsoft signing/HLK requirements, RT residency, rollback and physical playback remain separate gates.'
