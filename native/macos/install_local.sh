#!/usr/bin/env bash
# Reemplazo personal en un mismo volumen. No abre la aplicación ni toca sesiones.
set -euo pipefail
fail() { echo "$*" >&2; exit 1; }
[[ $# == 3 && "$(uname -s)" == Darwin && "$EUID" != 0 ]] ||
  fail "Uso en macOS, sin sudo: bash install_local.sh APP DIRECTORIO VERSION"
source_app="$1"
directory="$2"
version="$3"
verify="$(cd "$(dirname "$0")" && pwd -P)/verify_bundle.sh"
name="LJ-EQ Studio.app"
[[ -d "$source_app" && ! -L "$source_app" && "$directory" == /* && ! -L "$directory" ]] ||
  fail "Selecciona una app y una carpeta de destino absoluta, sin enlaces."
source_app="$(cd "$source_app" && pwd -P)"
require_closed() {
  if /usr/bin/pgrep -x LJEQStudio >/dev/null; then
    fail "Cierra LJ-EQ Studio con ⌘Q antes de actualizar."
  else
    [[ $? == 1 ]] || fail "No se pudo comprobar si Studio está abierto."
  fi
}
require_closed
bash "$verify" "$source_app" "$version"
mkdir -p "$directory"
directory="$(cd "$directory" && pwd -P)"
target="$directory/$name"
[[ -w "$directory" && "$directory" != "$source_app/"* && "$directory" != "$source_app" &&
   "$source_app" != "$target" && "$source_app" != "$target/"* ]] ||
  fail "La carpeta de destino debe ser independiente y permitir la escritura sin sudo."

work="$directory/.LJ-EQ-install"
mkdir -m 700 "$work" || fail "No se puede reservar la carpeta de instalación. Comprueba los permisos y otras actualizaciones."
candidate="$work/$name"
previous=''
pending=0
finish() {
  local status=$?
  trap - EXIT HUP INT TERM
  set +e
  if ((pending)); then
    # Si la segunda operación de renombrado terminó, aparta la copia fallida.
    if [[ ! -e "$candidate" && -d "$target" && ! -L "$target" ]]; then
      mv "$target" "$candidate"
    fi
    if [[ -n "$previous" && -d "$previous" && ! -e "$target" && ! -L "$target" ]]; then
      mv "$previous" "$target" && echo "Copia anterior restaurada." >&2
    fi
  fi
  if [[ -n "$previous" && -d "$previous" ]]; then
    echo "Copia anterior conservada en $previous"
  elif [[ -n "$previous" ]]; then
    rmdir "$(dirname "$previous")"
  fi
  rm -rf -- "$candidate"
  rmdir "$work"
  exit "$status"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM
/usr/bin/ditto "$source_app" "$candidate"
/usr/bin/codesign --verify --deep --strict "$candidate"
require_closed
if [[ -e "$target" || -L "$target" ]]; then
  # Las versiones anteriores a 10.4 carecen de icono y usaban CFBundleVersion=1.
  # Exige identidad y firma correctas sin imponerles el formato nuevo.
  plist="$target/Contents/Info.plist"
  [[ -d "$target" && ! -L "$target" && -f "$plist" && ! -L "$plist" &&
     -x "$target/Contents/MacOS/LJEQStudio" &&
     "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$plist")" == com.ljeq.studio &&
     "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$plist")" == LJEQStudio &&
     "$(/usr/libexec/PlistBuddy -c 'Print :CFBundlePackageType' "$plist")" == APPL ]] ||
    fail "El destino no es una copia reconocida de LJ-EQ Studio. Se conserva intacto."
  /usr/bin/codesign --verify --deep --strict "$target"
  backup_dir="$(mktemp -d "$directory/.LJ-EQ-anterior.XXXXXX")"
  previous="$backup_dir/$name"
  pending=1
  mv "$target" "$previous"
fi
[[ ! -e "$target" && ! -L "$target" ]] || fail "El destino cambió durante la actualización."
pending=1
mv "$candidate" "$target"
bash "$verify" "$target" "$version"
pending=0
echo "LJ-EQ Studio $version instalado en $target"
