#!/usr/bin/env bash
# Generate a real macOS Xcode application target using the shared native engine.
# No installation, capture, distribution signing or GitHub Actions.
set -euo pipefail
cd "$(dirname "$0")"
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || { echo "Apple Silicon macOS required"; exit 1; }
[[ $# -le 1 && ( $# == 0 || "${1:-}" == "--build" ) ]] || { echo "Usage: bash Abrir-Xcode-macos.sh [--build]"; exit 2; }
command -v cmake >/dev/null || { echo "Install CMake first"; exit 1; }
xcodebuild -version
xcrun --find swiftc >/dev/null
sdk="$(xcrun --sdk macosx --show-sdk-version)"
IFS=. read -r major minor _ <<< "$sdk"
[[ "$major" =~ ^[0-9]+$ && "${minor:-0}" =~ ^[0-9]+$ ]] || exit 1
(( major > 14 || (major == 14 && ${minor:-0} >= 2) )) || { echo "macOS SDK 14.2+ required"; exit 1; }
build="native-macos-xcode-build"
cmake -S native -B "$build" -G Xcode \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.2 \
  -DBUILD_TESTING=ON -DLJEQ_MACOS_STUDIO=ON -DLJEQ_MACOS_PCM_TRIAL=ON -DLJEQ_MACOS_TAP_TRIAL=ON
project="$build/LJEQNative.xcodeproj"
[[ -d "$project" ]] || { echo "Xcode project missing"; exit 1; }
if [[ "${1:-}" == "--build" ]]; then
  xcodebuild -project "$project" -scheme LJEQStudio -configuration Release -destination 'platform=macOS,arch=arm64' build
  app="$build/Release/LJEQStudio.app"
  bash native/macos/verify_bundle.sh "$app" "$(cat native/VERSION)"
  echo "Local Xcode Release bundle verified; no physical audio test performed."
else
  open "$project"
  echo "Select scheme LJEQStudio, destination My Mac, then Command-R."
fi
