#!/usr/bin/env bash
# Read-only verification of an existing local bundle and a temporary relocated copy.
set -euo pipefail
[[ "$(uname -s)" == Darwin ]] || { echo "macOS required"; exit 1; }
[[ $# == 2 ]] || { echo "Usage: bash verify_bundle.sh APP VERSION"; exit 2; }
app="$1"; version="$2"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
stage="$(mktemp -d "${TMPDIR:-/tmp}/ljeq-install.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
check_bundle() {
  local root="$1" iconset="$stage/$2.iconset" plist exe lib dep icon
  plist="$root/Contents/Info.plist"
  exe="$root/Contents/MacOS/LJEQStudio"
  lib="$root/Contents/Frameworks/libljeq_native.dylib"
  icon="$root/Contents/Resources/Studio.icns"
  [[ -f "$plist" && -x "$exe" && -f "$lib" && -s "$icon" && ! -L "$icon" ]] || return 1
  /usr/bin/plutil -lint "$plist"
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$plist")" == com.ljeq.studio ]]
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$plist")" == LJEQStudio ]]
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$plist")" == "$version" ]]
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$plist")" == "$version" ]]
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIconFile' "$plist")" == Studio.icns ]]
  [[ -n "$(/usr/libexec/PlistBuddy -c 'Print :NSAudioCaptureUsageDescription' "$plist")" ]]
  xcrun lipo "$exe" -verify_arch arm64
  xcrun lipo "$lib" -verify_arch arm64
  /usr/bin/codesign --verify --deep --strict "$root"
  /usr/bin/iconutil -c iconset -o "$iconset" "$icon"
  [[ -s "$iconset/icon_16x16.png" && -s "$iconset/icon_128x128.png" && -s "$iconset/icon_512x512@2x.png" ]]
  # Native library must resolve from the relocated app, not the build folder.
  # Read the entire output. With pipefail, early grep -q success can send
  # SIGPIPE to otool on large executables and falsely fail validation.
  xcrun otool -L "$exe" | grep -E '^[[:space:]]+(@rpath/libljeq_native\.dylib|@executable_path/\.\./Frameworks/libljeq_native\.dylib)[[:space:]]' >/dev/null
  xcrun otool -l "$exe" | awk '
    $1 == "cmd" { rpath = ($2 == "LC_RPATH") }
    rpath && $1 == "path" && $2 == "@executable_path/../Frameworks" { found = 1 }
    END { exit found ? 0 : 1 }'
  for dep in "$exe" "$lib"; do
    xcrun otool -L "$dep" | tail -n +2 | awk '{print $1}' | awk '
      /^\/usr\/lib\// || /^\/System\/Library\// || /^@rpath\// || /^@loader_path\// || /^@executable_path\// {next}
      {print "Unexpected absolute dependency: "$0 > "/dev/stderr"; bad=1} END{exit bad?1:0}'
  done
}
check_bundle "$app" original
/usr/bin/ditto "$app" "$stage/LJ-EQ Studio.app"
check_bundle "$stage/LJ-EQ Studio.app" relocated
echo "PASS: signed local bundle, version, Retina icon, arm64, dependency paths and relocated copy."
echo "No installation, launch, Gatekeeper assessment or notarization was performed."
