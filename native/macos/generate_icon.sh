#!/usr/bin/env bash
# Build the Finder/Dock icon from the same artwork used by the Windows app.
set -euo pipefail
export LC_ALL=C
[[ $# == 2 && "$1" == /*.ico && "$2" == /*.icns ]] || {
  echo 'Usage: bash generate_icon.sh /path/to/ljeq_studio.ico /path/to/Studio.icns' >&2
  exit 2
}
ico="$1"
dest="$2"
[[ -s "$ico" && ! -d "$dest" ]] || exit 1
mkdir -p "$(dirname "$dest")"
stage="$(mktemp -d "$(dirname "$dest")/.ljeq-icon.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
iconset="$stage/Studio.iconset"
mkdir "$iconset"

# Image converters may choose the first (16px) ICO frame. Read the directory
# directly on little-endian macOS and extract the embedded PNGs losslessly.
# In an ICO directory entry, zero for both dimensions denotes 256 x 256.
read -r reserved type count <<< "$(od -An -N 6 -t u2 "$ico")"
[[ "$reserved" == 0 && "$type" == 1 ]] && ((count > 0 && count <= 256)) || exit 1
for ((i=0; i<count; ++i)); do
  read -r dims format size offset <<< "$(od -An -j "$((6 + 16*i))" -N 16 -t u4 "$ico")"
  case $((dims & 65535)) in
    0) pixels=256 ;;
    32896) pixels=128 ;; # 0x8080
    *) continue ;;
  esac
  frame="$stage/$pixels.png"
  dd if="$ico" of="$frame" bs=1 skip="$offset" count="$size" 2>/dev/null
  [[ "$(od -An -N 8 -t x1 "$frame" | tr -d '[:space:]')" == 89504e470d0a1a0a ]] || exit 1
done
[[ -s "$stage/256.png" ]] || { echo 'Missing 256px PNG in Studio ICO' >&2; exit 1; }
for points in 16 32 128 256 512; do
  for scale in 1 2; do
    pixels=$((points * scale))
    suffix=''
    if ((scale == 2)); then suffix='@2x'; fi
    image="$iconset/icon_${points}x${points}${suffix}.png"
    if [[ -s "$stage/$pixels.png" ]]; then
      cp "$stage/$pixels.png" "$image"
    else
      /usr/bin/sips -z "$pixels" "$pixels" "$stage/256.png" --out "$image" >/dev/null
    fi
  done
done
/usr/bin/iconutil -c icns -o "$stage/Studio.icns" "$iconset"
mv -f "$stage/Studio.icns" "$dest"
