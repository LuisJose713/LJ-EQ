# Local QA preparation only. Publication is a separate, reviewed operation
# after independent installer signature checks; never publish unsigned QA.
param([Parameter(Mandatory)][string]$Novedades)
$ErrorActionPreference = 'Stop'
$utf8 = [Text.UTF8Encoding]::new($false)
$version = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'native/VERSION')).Trim()
if ($version -notmatch '^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})$') {
    throw 'Version invalida.'
}
$Novedades = $Novedades.Trim()
if (!$Novedades -or $Novedades -match '[\x00-\x1f\x7f]' -or $utf8.GetByteCount($Novedades) -gt 500) {
    throw 'Escribe las novedades en una linea de hasta 500 bytes UTF-8.'
}
& (Join-Path $PSScriptRoot 'Crear-native-installer.cmd') --build-only
if ($LASTEXITCODE -ne 0) { throw 'Fallo la compilacion, las pruebas o el empaquetado.' }
$directory = Join-Path $PSScriptRoot 'native-packages'
$installer = Get-Item -LiteralPath (Join-Path $directory "LJ-EQ-Studio-$version-x64-Setup-UNSIGNED.exe")
if ($installer.Length -le 0) { throw 'Instalador vacio.' }
$hash = (Get-FileHash -LiteralPath $installer.FullName -Algorithm SHA256).Hash
$notes = Join-Path $directory "LJ-EQ-Studio-$version-QA.txt"
[IO.File]::WriteAllLines($notes,@("Version: $version","SHA256: $hash","Novedades: $Novedades",'UNSIGNED-QA; no publicar como actualizacion estable.'),$utf8)
Write-Host "Candidato local: $($installer.FullName)"
Write-Host 'No se modificaron downloads/windows ni el canal de actualizaciones.'
