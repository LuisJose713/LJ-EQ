#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ "$(uname -s)" != Darwin ]]; then echo 'Ejecuta este generador en macOS.'; exit 1; fi
JDK="$(/usr/libexec/java_home -v 21 2>/dev/null || true)"
if [[ -z "$JDK" || ! -x "$JDK/bin/jpackage" ]]; then
  echo 'Para GENERAR la app una sola vez, instala Temurin JDK 21 para tu arquitectura (Apple Silicon o Intel).'
  echo 'https://adoptium.net/temurin/releases/?version=21'; exit 1
fi
DEST="$PWD/Portable-Mac-$(uname -m)"
if [[ -e "$DEST/LJ-EQ.app" ]]; then DEST="$DEST-$(date +%Y%m%d-%H%M%S)"; fi
mkdir -p "$DEST"
"$JDK/bin/jpackage" --type app-image --name LJ-EQ --app-version 0.4.0 --input "$PWD/input" --main-jar LJ-EQ.jar --main-class lj.eq.Main --dest "$DEST" --add-modules java.desktop,java.prefs,java.net.http --mac-package-identifier com.ljaudio.ljeq
[[ -x "$DEST/LJ-EQ.app/Contents/MacOS/LJ-EQ" && -f "$DEST/LJ-EQ.app/Contents/app/LJ-EQ.jar" && -d "$DEST/LJ-EQ.app/Contents/runtime" ]]
echo "App autónoma: $DEST/LJ-EQ.app"
open "$DEST"
