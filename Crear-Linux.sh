#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
[[ $(uname -s) == Linux ]] || { echo 'Ejecutar en Linux'; exit 1; }
JDK=${JAVA_HOME:-$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")}
[[ -x "$JDK/bin/jpackage" ]] && grep -Eq '^JAVA_VERSION="21([."-]|$)' "$JDK/release" || { echo 'Se requiere JDK 21 completo para construir'; exit 1; }
DEST=$(mktemp -d "$PWD/Portable-Linux-XXXXXX")
mkdir -p "$DEST/classes" "$DEST/test-audio" "$DEST/input"
"$JDK/bin/javac" --release 17 -encoding UTF-8 -d "$DEST/classes" src/lj/eq/*.java
"$JDK/bin/jar" --create --file "$DEST/input/LJ-EQ.jar" --main-class lj.eq.Main -C "$DEST/classes" lj
"$JDK/bin/java" tools/GenerateDemo.java "$DEST/test-audio/Prueba-de-cuerdas.wav"
"$JDK/bin/javac" --release 17 -encoding UTF-8 -cp "$DEST/classes" -d "$DEST/classes" tests/lj/eq/*.java
for test in EditorTest StudioTest ProTest SignalProfileTest BandVerificationTest ProfileFileTest ProcessingStatsTest RmsTest ChannelModeTest StereoTest ReleaseLookupTest NavigationTest SessionAutosaveTest EquipmentProfileTest GlobalAudioFormatsTest; do "$JDK/bin/java" -Djava.awt.headless=true -cp "$DEST/classes" "lj.eq.$test"; done
"$JDK/bin/java" -Djava.awt.headless=true -cp "$DEST/classes" lj.eq.AudioTest "$DEST/test-audio/Prueba-de-cuerdas.wav"
"$JDK/bin/jpackage" --type app-image --name LJ-EQ --app-version 0.4.11 --input "$DEST/input" --main-jar LJ-EQ.jar --main-class lj.eq.Main --dest "$DEST" --add-modules java.desktop,java.prefs,java.net.http
[[ -x "$DEST/LJ-EQ/bin/LJ-EQ" ]]
echo "Aplicacion autonoma: $DEST/LJ-EQ/bin/LJ-EQ"
