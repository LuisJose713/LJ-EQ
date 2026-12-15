#!/usr/bin/env bash
# Local, opt-in audit of the portable C++ core. No hardware or driver changes.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build="${1:-$root/build-memory-audit}"
san="${LJEQ_SANITIZER:-address,undefined}"
case "$san" in
  address,undefined) export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:halt_on_error=1}"; export UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1:print_stacktrace=1}" ;;
  thread) export TSAN_OPTIONS="${TSAN_OPTIONS:-halt_on_error=1}" ;;
  *) echo "Use LJEQ_SANITIZER=address,undefined or thread" >&2; exit 2 ;;
esac
flags="-fsanitize=$san -fno-omit-frame-pointer -fno-sanitize-recover=all"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=ON \
  -DCMAKE_C_COMPILER="${CC:-clang}" -DCMAKE_CXX_COMPILER="${CXX:-clang++}" \
  "-DCMAKE_C_FLAGS=$flags" "-DCMAKE_CXX_FLAGS=$flags" \
  "-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=$san" "-DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=$san"
cmake --build "$build" --parallel "${LJEQ_JOBS:-2}" --target \
  ljeq_audio_fifo_test ljeq_concurrent_audio_test ljeq_latest_control_test \
  ljeq_effect_reset_test ljeq_analysis_worker_test ljeq_studio_session_test \
  ljeq_spectrum_tap_test ljeq_api_test
ctest --test-dir "$build" --output-on-failure --no-tests=error --timeout 180 \
  -R '^native_(audio_fifo|concurrent_audio|latest_control|effect_reset|analysis_worker|studio_session|spectrum_tap|c_abi)$'
