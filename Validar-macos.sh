#!/usr/bin/env bash
# Local source build and synthetic regressions; no Actions, packaging or capture.
set -euo pipefail
cd "$(dirname "$0")"
[[ "$(uname -s)" == Darwin ]] || { echo "macOS is required"; exit 1; }
[[ "$(uname -m)" == arm64 ]] || { echo "Apple Silicon native shell required"; exit 1; }
command -v cmake >/dev/null || { echo "Install CMake before building"; exit 1; }
xcrun --find clang++ >/dev/null
xcrun --find swiftc >/dev/null
sdk="$(xcrun --sdk macosx --show-sdk-version)"
IFS=. read -r sdk_major sdk_minor _ <<< "$sdk"
[[ "$sdk_major" =~ ^[0-9]+$ && "${sdk_minor:-0}" =~ ^[0-9]+$ ]] || { echo "Cannot identify macOS SDK: $sdk"; exit 1; }
(( sdk_major > 14 || (sdk_major == 14 && ${sdk_minor:-0} >= 2) )) || { echo "macOS SDK 14.2 or newer required; update Xcode / Command Line Tools."; exit 1; }
cmake -S native -B native-macos-local-build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.2 \
  -DBUILD_TESTING=ON -DLJEQ_MACOS_PCM_TRIAL=ON -DLJEQ_MACOS_TAP_TRIAL=ON -DLJEQ_MACOS_STUDIO=ON
cmake --build native-macos-local-build --parallel 3
ctest --test-dir native-macos-local-build --output-on-failure --no-tests=error
app="native-macos-local-build/LJ-EQ Studio.app"
exe="$app/Contents/MacOS/LJEQStudio"
dylib="$app/Contents/Frameworks/libljeq_native.dylib"
[[ -x "$exe" && -f "$dylib" ]] || { echo "Studio bundle incomplete"; exit 1; }
plutil -lint "$app/Contents/Info.plist"
xcrun lipo "$exe" -verify_arch arm64
xcrun lipo "$dylib" -verify_arch arm64
# Sign nested code first; local ad-hoc signature only, never Developer ID.
codesign --force --sign - "$dylib"
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
echo "Studio bundle validated structurally and ad-hoc signed for local testing."
echo "This does not verify audio permissions, listening, notarization or distribution."
echo "Local build and synthetic tests complete. No system audio was captured."
echo "Optional explicit capture (requires permission, with music playing):"
echo "native-macos-local-build/ljeq_macos_tap_probe.app/Contents/MacOS/ljeq_macos_tap_probe --capture"

echo 'Editor local (sin audio conectado): open "native-macos-local-build/LJ-EQ Studio.app"'

echo "Optional silent physical output callback check (music remains unmodified):"
echo "native-macos-local-build/ljeq_macos_tap_probe.app/Contents/MacOS/ljeq_macos_tap_probe --output-check"

echo "Experimental audible lab (explicit consent, silent preflight, then five-second -6 dB test):"
echo "native-macos-local-build/ljeq_macos_tap_probe.app/Contents/MacOS/ljeq_macos_tap_probe --audible-lab"
