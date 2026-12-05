param([Parameter(Mandatory)][string]$Novedades)
$ErrorActionPreference = 'Stop'
$utf8 = [Text.UTF8Encoding]::new($false)
$version = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'native/VERSION')).Trim()
$semver = '^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})$'
if ($version -notmatch $semver) { throw 'Usa una version como 0.7.0 en native/VERSION.' }
$Novedades = $Novedades.Trim()
if (!$Novedades -or $Novedades -match '[\x00-\x1f\x7f]' -or $utf8.GetByteCount($Novedades) -gt 500) {
    throw 'Escribe las novedades en una linea de hasta 500 bytes UTF-8.'
}

$directory = Join-Path $PSScriptRoot 'downloads/windows'
$channel = Join-Path $directory 'channel.txt'
$last = [IO.File]::ReadAllLines($channel, $utf8)
if ($last.Length -ne 3 -or $last[0] -ne 'LJEQ-WINDOWS-1' -or $last[1] -notmatch $semver) {
    throw 'Revisa el canal de actualizaciones existente.'
}
if ([version]$version -le [version]$last[1]) { throw "Sube native/VERSION por encima de $($last[1])." }
$zipName = "LJ-EQ-Studio-$version-x64.zip"
$archive = Join-Path $directory $zipName
if ([IO.File]::Exists($archive)) { throw "Ya existe $zipName. Revisa los cambios pendientes o usa una version nueva." }

& (Join-Path $PSScriptRoot 'Validar-native-windows.cmd')
if ($LASTEXITCODE -ne 0) { throw 'Fallo la compilacion, las pruebas o el empaquetado.' }
$built = Join-Path (Join-Path $PSScriptRoot 'native-packages') $zipName
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead($built)
try {
    $names = @($zip.Entries | ForEach-Object { $_.Name })
    foreach ($required in 'ljeq_editor_preview.exe','ljeq_native.dll','PORTABLE.txt') {
        if ($names -notcontains $required) { throw "El ZIP no contiene $required." }
    }
} finally { $zip.Dispose() }

# Install the complete archive first. A reader can always resolve a published channel.
$temporary = Join-Path $directory ([IO.Path]::GetRandomFileName())
$copied = $false
try {
    [IO.File]::WriteAllText($temporary, "LJEQ-WINDOWS-1`n$version`n$Novedades`n", $utf8)
    [IO.File]::Copy($built, $archive, $false)
    $copied = $true
    [IO.File]::Replace($temporary, $channel, [System.Management.Automation.Language.NullString]::Value)
} catch {
    if ($copied) { [IO.File]::Delete($archive) }
    throw
} finally { [IO.File]::Delete($temporary) }
Write-Host "Listo para subir a main junto con el codigo: downloads/windows/$zipName y channel.txt"
