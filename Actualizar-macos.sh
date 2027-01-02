#!/usr/bin/env bash
# Construye y valida antes de sustituir la copia personal. No abre Studio.
set -euo pipefail
[[ $# == 0 && "$(uname -s)" == Darwin && "$EUID" != 0 ]] || {
  echo "Ejecuta bash Actualizar-macos.sh en tu Mac, sin sudo." >&2
  exit 2
}
cd "$(dirname "$0")"
name="LJ-EQ Studio.app"
directory="$HOME/Applications"
if [[ ! -e "$directory/$name" && ! -L "$directory/$name" &&
      ( -e "/Applications/$name" || -L "/Applications/$name" ) ]]; then
  directory=/Applications
fi
if /usr/bin/pgrep -x LJEQStudio >/dev/null; then
  echo "Cierra LJ-EQ Studio con ⌘Q antes de actualizar." >&2
  exit 1
fi
bash Validar-macos.sh
bash native/macos/install_local.sh "native-macos-local-build/$name" "$directory" "$(cat native/VERSION)"
