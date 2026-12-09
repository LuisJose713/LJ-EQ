#!/usr/bin/env bash
# Produce local release candidates only from an already Developer ID signed,
# notarized and stapled app. No signing credentials, upload or installation.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")"
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || { echo "Native Apple Silicon macOS required"; exit 1; }
[[ $# == 4 ]] || { echo 'Usage: bash Preparar-distribucion-macos.sh APP TEAM_ID NEW_OUTPUT_DIRECTORY "Release notes"'; exit 2; }
app="$1"; team="$2"; out="$3"; notes="$4"
version="$(cat native/VERSION)"
[[ "$version" =~ ^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})$ ]] || exit 2
[[ "$team" =~ ^[A-Z0-9]{10}$ ]] || { echo "Expected Apple Developer Team ID"; exit 2; }
[[ -n "$notes" && ${#notes} -le 500 && "$notes" != *$'\n'* && "$notes" != *$'\r'* ]] || exit 2
if printf '%s' "$notes" | grep -q '[[:cntrl:]]'; then echo "Invalid release notes"; exit 2; fi
[[ -d "$app" && ! -L "$app" && ! -e "$out" && ! -L "$out" ]] || { echo "Provide an app and a new output directory"; exit 2; }
app="$(cd "$app" && pwd -P)"
requirement="anchor apple generic and identifier \"com.ljeq.studio\" and certificate leaf[subject.OU] = \"$team\" and certificate leaf[field.1.2.840.113635.100.6.1.13] exists"
verify_signed_app() {
  local candidate="$1"
  bash native/macos/verify_bundle.sh "$candidate" "$version"
  /usr/bin/codesign --verify --strict -R "$requirement" "$candidate"
  /usr/sbin/spctl --assess --type execute --verbose=2 "$candidate"
  xcrun stapler validate "$candidate"
}
verify_signed_app "$app"
stage="$(mktemp -d "${TMPDIR:-/tmp}/ljeq-release.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
mkdir "$stage/payload" "$stage/extracted"
name="LJ-EQ-Studio-$version-macOS-arm64"
zip="$stage/$name.zip"
# Use a canonical bundle name independent of the input path.
ditto "$app" "$stage/payload/LJ-EQ Studio.app"
ditto -c -k --keepParent "$stage/payload/LJ-EQ Studio.app" "$zip"
size="$(stat -f '%z' "$zip")"
(( size>0 && size<=536870912 )) || { echo "ZIP outside supported bounds"; exit 1; }
digest="$(shasum -a 256 "$zip" | awk '{print $1}')"
[[ "$digest" =~ ^[0-9a-f]{64}$ ]] || exit 1
ditto -x -k "$zip" "$stage/extracted"
verify_signed_app "$stage/extracted/LJ-EQ Studio.app"
# Validate manifest with the same Swift parser the application uses.
printf 'LJEQ-MACOS-2\n%s\n%s\n%s\n%s\n' "$version" "$digest" "$size" "$notes" > "$stage/channel.txt"
cat > "$stage/CheckManifest.swift" <<'SWIFT'
import Foundation
@main struct CheckManifest {
    static func main() throws {
        guard CommandLine.arguments.count == 2,
              MacRelease.parse(try Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[1]))) != nil else {
            throw CocoaError(.fileReadCorruptFile)
        }
    }
}
SWIFT
xcrun swiftc -swift-version 5 -warnings-as-errors -parse-as-library native/macos/MacRelease.swift "$stage/CheckManifest.swift" -o "$stage/check-manifest"
"$stage/check-manifest" "$stage/channel.txt"
# Disk image is a local QA candidate, not a notarized distribution container.
ln -s /Applications "$stage/payload/Applications"
hdiutil create -volname "LJ-EQ Studio" -srcfolder "$stage/payload" -format UDZO -ov "$stage/$name-QA.dmg"
hdiutil verify "$stage/$name-QA.dmg"
mkdir -m 700 "$out"
cp "$zip" "$stage/channel.txt" "$stage/$name-QA.dmg" "$out/"
printf '%s  %s.zip\n' "$digest" "$name" > "$out/SHA256SUMS.txt"
echo "Local ZIP candidate and QA DMG created. No upload, installation or publication."
echo "DMG container itself requires signing/notarization before public distribution."
echo "Review actual installation, audio, update and rollback on hardware before publishing the channel."
