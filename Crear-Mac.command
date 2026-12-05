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
[[ -f src/lj/eq/Main.java ]] || { echo "Descarga el código fuente completo"; exit 1; }
if [[ -f src/lj/eq/Main.java ]]; then
  INPUT="$DEST/input"
  mkdir -p "$DEST/classes" "$DEST/test-audio" "$INPUT"
  "$JDK/bin/javac" --release 17 -encoding UTF-8 -d "$DEST/classes" src/lj/eq/*.java
  "$JDK/bin/jar" --create --file "$INPUT/LJ-EQ.jar" --main-class lj.eq.Main -C "$DEST/classes" lj
  "$JDK/bin/java" tools/GenerateDemo.java "$DEST/test-audio/Prueba-de-cuerdas.wav"
  "$JDK/bin/javac" --release 17 -encoding UTF-8 -cp "$DEST/classes" -d "$DEST/classes" tests/lj/eq/*.java
  for test in EditorTest StudioTest ProTest SignalProfileTest BandVerificationTest ProfileFileTest ProcessingStatsTest RmsTest ChannelModeTest StereoTest ReleaseLookupTest NavigationTest SessionAutosaveTest EquipmentProfileTest GlobalAudioFormatsTest; do "$JDK/bin/java" -Djava.awt.headless=true -cp "$DEST/classes" "lj.eq.$test"; done
  "$JDK/bin/java" -Djava.awt.headless=true -cp "$DEST/classes" lj.eq.AudioTest "$DEST/test-audio/Prueba-de-cuerdas.wav"
fi
"$JDK/bin/jpackage" --type app-image --name LJ-EQ --app-version 0.4.11 --input "$INPUT" --main-jar LJ-EQ.jar --main-class lj.eq.Main --dest "$DEST" --add-modules java.desktop,java.prefs,java.net.http --mac-package-identifier com.ljaudio.ljeq
[[ -x "$DEST/LJ-EQ.app/Contents/MacOS/LJ-EQ" && -f "$DEST/LJ-EQ.app/Contents/app/LJ-EQ.jar" && -d "$DEST/LJ-EQ.app/Contents/runtime" ]]
echo "App autónoma: $DEST/LJ-EQ.app"
open "$DEST"
