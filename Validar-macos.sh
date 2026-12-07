#!/usr/bin/env bash
# Local source build and synthetic regressions; no Actions, packaging or capture.
set -euo pipefail
cd "$(dirname "$0")"
[[ "$(uname -s)" == Darwin ]] || { echo "macOS is required"; exit 1; }
[[ "$(uname -m)" == arm64 ]] || { echo "Apple Silicon native shell required"; exit 1; }
command -v cmake >/dev/null || { echo "Install CMake before building"; exit 1; }
xcrun --find clang++ >/dev/null
cmake -S native -B native-macos-local-build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.2 \
  -DBUILD_TESTING=ON -DLJEQ_MACOS_PCM_TRIAL=ON -DLJEQ_MACOS_TAP_TRIAL=ON -DLJEQ_MACOS_STUDIO=ON
cmake --build native-macos-local-build --parallel 3
ctest --test-dir native-macos-local-build --output-on-failure --no-tests=error
echo "Local build and synthetic tests complete. No system audio was captured."
echo "Optional explicit capture (requires permission, with music playing):"
echo "native-macos-local-build/ljeq_macos_tap_probe.app/Contents/MacOS/ljeq_macos_tap_probe --capture"

echo 'Editor local (sin audio conectado): open "native-macos-local-build/LJ-EQ Studio.app"'

echo "Optional silent physical output callback check (music remains unmodified):"
echo "native-macos-local-build/ljeq_macos_tap_probe.app/Contents/MacOS/ljeq_macos_tap_probe --output-check"

echo "Experimental audible lab (explicit consent, silent preflight, then five-second -6 dB test):"
echo "native-macos-local-build/ljeq_macos_tap_probe.app/Contents/MacOS/ljeq_macos_tap_probe --audible-lab"
