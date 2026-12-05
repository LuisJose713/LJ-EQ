$ErrorActionPreference = 'Stop'
try {
    $root = $PSScriptRoot
    $candidates = @()
    if ($env:JAVA_HOME) { $candidates += $env:JAVA_HOME }
    $cmd = Get-Command jpackage.exe -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += (Split-Path (Split-Path $cmd.Source -Parent) -Parent) }
    foreach ($base in @("$env:ProgramFiles\Eclipse Adoptium", "$env:ProgramFiles\Java", "$env:ProgramFiles\Microsoft")) {
        if (Test-Path -LiteralPath $base) {
            $candidates += @(Get-ChildItem -LiteralPath $base -Directory -Filter 'jdk-21*' | Sort-Object Name -Descending | ForEach-Object FullName)
        }
    }
    $jdk = $null
    foreach ($candidate in $candidates) {
        $jp = Join-Path $candidate 'bin\jpackage.exe'
        $versionFile = Join-Path $candidate 'release'
        if ((Test-Path -LiteralPath $jp) -and (Test-Path -LiteralPath $versionFile)) {
            if ((Get-Content -LiteralPath $versionFile -Raw) -match '(?m)^JAVA_VERSION="21(?:[.\-"]|$)') { $jdk = $candidate; break }
        }
    }
    if (-not $jdk) { throw 'No se encontro JDK 21 completo. Instale Temurin JDK 21 para generar el portable una sola vez.' }
    $output = Join-Path $root 'Portable-Windows'
    if (Test-Path -LiteralPath (Join-Path $output 'LJ-EQ')) { $output = Join-Path $root ('Portable-Windows-' + [Guid]::NewGuid().ToString('N').Substring(0,8)) }
    New-Item -ItemType Directory -Path $output -Force | Out-Null
    if (Test-Path -LiteralPath (Join-Path $root 'src\lj\eq\Main.java')) {
        $build = Join-Path $output 'classes'
        $inputDir = Join-Path $output 'input'
        New-Item -ItemType Directory -Path $build,$inputDir,(Join-Path $inputDir 'audio') -Force | Out-Null
        $sources = @(Get-ChildItem -LiteralPath (Join-Path $root 'src\lj\eq') -Filter '*.java' | ForEach-Object FullName)
        & (Join-Path $jdk 'bin\javac.exe') --release 17 -encoding UTF-8 -d $build @sources
        if ($LASTEXITCODE -ne 0) { throw 'Error compilando fuentes' }
        & (Join-Path $jdk 'bin\jar.exe') --create --file (Join-Path $inputDir 'LJ-EQ.jar') --main-class lj.eq.Main -C $build lj
        if ($LASTEXITCODE -ne 0) { throw 'Error generando JAR' }
        & (Join-Path $jdk 'bin\java.exe') (Join-Path $root 'tools\GenerateDemo.java') (Join-Path $inputDir 'audio\Prueba-de-cuerdas.wav')
        if ($LASTEXITCODE -ne 0) { throw 'Error generando audio de prueba' }
    } else { $inputDir = Join-Path $root 'input' }
    $package = Join-Path $jdk 'bin\jpackage.exe'
    $runtimeModules = 'java.desktop,java.prefs,java.net.http'
    Write-Host "JDK utilizado: $jdk"
    & $package --type app-image --name LJ-EQ --app-version 0.4.8 --input $inputDir --main-jar LJ-EQ.jar --main-class lj.eq.Main --dest $output --add-modules $runtimeModules
    if ($LASTEXITCODE -ne 0) { throw "jpackage fallo: $LASTEXITCODE" }
    $app = Join-Path $output 'LJ-EQ'
    foreach ($required in @('LJ-EQ.exe','runtime\bin\server\jvm.dll','app\LJ-EQ.jar','app\audio\Prueba-de-cuerdas.wav')) {
        if (-not (Test-Path -LiteralPath (Join-Path $app $required) -PathType Leaf)) { throw "Falta un archivo del paquete: $required" }
    }
    Write-Host "Portable creado: $app" -ForegroundColor Green
    Write-Host 'Copie la carpeta LJ-EQ completa a otro PC. Abra LJ-EQ.exe; no requiere instalar Java.'
    exit 0
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 1
}
