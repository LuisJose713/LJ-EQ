#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ "$(uname -s)" != Darwin ]]; then
  echo "Se requiere macOS con Xcode y el SDK de iOS." >&2
  exit 1
fi
for tool in xcodegen xcodebuild xcrun python3; do
  command -v "$tool" >/dev/null || { echo "Falta $tool." >&2; exit 1; }
done
xcodebuild -version
xcodegen generate
if [[ $# -gt 1 ]]; then
  echo 'Uso: bash Validar-iOS.sh ["platform=iOS Simulator,id=UUID"]' >&2
  exit 2
fi
if [[ $# -eq 1 ]]; then
  destination="$1"
  case "$destination" in
    'platform=iOS Simulator,'*) ;;
    *) echo "Solo se permiten simuladores iOS." >&2; exit 2 ;;
  esac
else
  device_id="$(xcrun simctl list devices available -j | python3 -c '
import json, re, sys
devices = json.load(sys.stdin)["devices"]
choices = []
for runtime, entries in devices.items():
    m = re.search(r"\.iOS-(\d+)-(\d+)(?:-(\d+))?$", runtime)
    if not m or int(m[1]) < 17:
        continue
    version = tuple(int(v or 0) for v in m.groups())
    for device in entries:
        if device.get("isAvailable") and device.get("name", "").startswith("iPhone"):
            choices.append((version, device.get("state") == "Booted", device["udid"]))
if not choices:
    sys.exit("No hay simuladores iPhone con iOS 17 o posterior.")
print(max(choices)[2])
')"
  destination="platform=iOS Simulator,id=$device_id"
fi
echo "Destino: $destination"
xcodebuild -project LJEQStudio.xcodeproj -scheme LJEQStudio -destination "$destination" -derivedDataPath DerivedData CODE_SIGNING_ALLOWED=NO -parallel-testing-enabled NO test
