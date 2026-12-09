#!/usr/bin/env bash
# Read-only verification of an existing local bundle and a temporary relocated copy.
set -euo pipefail
[[ "$(uname -s)" == Darwin ]] || { echo "macOS required"; exit 1; }
[[ $# == 2 ]] || { echo "Usage: bash verify_bundle.sh APP VERSION"; exit 2; }
app="$1"; version="$2"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
check_bundle() {
  local root="$1" plist exe lib dep
  plist="$root/Contents/Info.plist"
  exe="$root/Contents/MacOS/LJEQStudio"
  lib="$root/Contents/Frameworks/libljeq_native.dylib"
  [[ -f "$plist" && -x "$exe" && -f "$lib" ]] || return 1
  /usr/bin/plutil -lint "$plist"
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$plist")" == com.ljeq.studio ]]
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$plist")" == LJEQStudio ]]
  [[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$plist")" == "$version" ]]
  [[ -n "$(/usr/libexec/PlistBuddy -c 'Print :NSAudioCaptureUsageDescription' "$plist")" ]]
  xcrun lipo "$exe" -verify_arch arm64
  xcrun lipo "$lib" -verify_arch arm64
  /usr/bin/codesign --verify --deep --strict "$root"
  # Native library must resolve from the relocated app, not the build folder.
  xcrun otool -L "$exe" | grep -Eq '^[[:space:]]+(@rpath/libljeq_native\.dylib|@executable_path/\.\./Frameworks/libljeq_native\.dylib)[[:space:]]'
  xcrun otool -l "$exe" | grep -Fq '@executable_path/../Frameworks'
  for dep in "$exe" "$lib"; do
    xcrun otool -L "$dep" | tail -n +2 | awk '{print $1}' | awk '
      /^\/usr\/lib\// || /^\/System\/Library\// || /^@rpath\// || /^@loader_path\// || /^@executable_path\// {next}
      {print "Unexpected absolute dependency: "$0 > "/dev/stderr"; bad=1} END{exit bad?1:0}'
  done
}
check_bundle "$app"
stage="$(mktemp -d "${TMPDIR:-/tmp}/ljeq-install.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
/usr/bin/ditto "$app" "$stage/LJ-EQ Studio.app"
check_bundle "$stage/LJ-EQ Studio.app"
echo "PASS: signed local bundle, version, arm64, dependency paths and relocated copy."
echo "No installation, launch, Gatekeeper assessment or notarization was performed."
