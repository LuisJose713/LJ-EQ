#!/usr/bin/env bash
# Solo carpetas temporales. No ejecuta Studio ni escribe en Aplicaciones.
set -euo pipefail
[[ $# == 2 && "$(uname -s)" == Darwin ]] || { echo "Usage: bash install_local_test.sh APP VERSION"; exit 2; }
app="$1"
version="$2"
scripts="$(cd "$(dirname "$0")" && pwd -P)"
stage="$(mktemp -d "${TMPDIR:-/tmp}/ljeq-update.XXXXXX")"
stage="$(cd "$stage" && pwd -P)"
trap 'rm -rf -- "$stage"' EXIT
dir="$stage/Mis aplicaciones"
name="LJ-EQ Studio.app"
target="$dir/$name"
install() { bash "$scripts/install_local.sh" "$app" "$dir" "$version"; }
identity() { /usr/bin/stat -f '%d:%i' "$1"; }

# La actualización mueve la versión anterior completa, sin mezclar archivos.
install
first="$(identity "$target")"
install
second="$(identity "$target")"
backups=("$dir"/.LJ-EQ-anterior.*/"$name")
[[ "$second" != "$first" && ${#backups[@]} == 1 && "$(identity "${backups[0]}")" == "$first" ]]
/usr/bin/codesign --verify --deep --strict "${backups[0]}"

# Simular un fallo solo tras el reemplazo, sin añadir opciones de prueba al instalador.
cp "$scripts/install_local.sh" "$stage/install_local.sh"
cat >"$stage/verify_bundle.sh" <<'CHECK'
set -eu
if [[ "$1" == "$TEST_TARGET" ]]; then
  [[ "$(/usr/bin/stat -f '%d:%i' "$1")" != "$TEST_BEFORE" ]]
  touch "$TEST_MARKER"
  exit 1
fi
exec bash "$TEST_VERIFY" "$@"
CHECK
if TEST_TARGET="$target" TEST_BEFORE="$second" TEST_MARKER="$stage/failed" TEST_VERIFY="$scripts/verify_bundle.sh" \
   bash "$stage/install_local.sh" "$app" "$dir" "$version"; then exit 1; fi
[[ -f "$stage/failed" && "$(identity "$target")" == "$second" && ! -e "$dir/.LJ-EQ-install" ]]
bash "$scripts/verify_bundle.sh" "$target" "$version"

# El mismo nombre no autoriza sustituir un enlace ni otra app firmada.
mv "$target" "$stage/real.app"
ln -s "$stage/real.app" "$target"
if install; then exit 1; fi
[[ -L "$target" && "$(identity "$stage/real.app")" == "$second" ]]
unlink "$target"
mv "$stage/real.app" "$target"
/usr/bin/plutil -replace CFBundleIdentifier -string com.example.other "$target/Contents/Info.plist"
/usr/bin/codesign --force --sign - "$target"
if install; then exit 1; fi
[[ "$(identity "$target")" == "$second" && ! -e "$dir/.LJ-EQ-install" ]]
[[ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$target/Contents/Info.plist")" == com.example.other ]]
echo "PASS: instalación local, reemplazo, respaldo, restauración y rechazo de destinos ajenos."
