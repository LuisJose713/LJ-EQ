#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ "$(uname -s)" != Darwin ]]; then
  echo "Se requiere macOS con Xcode y el SDK de iOS." >&2
  exit 1
fi
command -v xcodegen >/dev/null || { echo "Instala XcodeGen primero." >&2; exit 1; }
xcodegen generate
if [[ $# -ne 1 ]]; then
  echo 'Uso: bash Validar-iOS.sh "platform=iOS Simulator,id=UUID"'
  xcodebuild -project LJEQStudio.xcodeproj -scheme LJEQStudio -showdestinations
  exit 2
fi
xcodebuild -project LJEQStudio.xcodeproj -scheme LJEQStudio -destination "$1" -derivedDataPath DerivedData CODE_SIGNING_ALLOWED=NO test
