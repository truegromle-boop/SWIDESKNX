#!/usr/bin/env bash
# Builds the DeskNX host harness and runs its scenario + self-test suite.
# Used locally (msys2 bash) and by GitHub Actions. Set SANITIZE=1 for ASan/UBSan.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

BUILD_DIR="${HOSTBUILD_DIR:-hostbuild/ci}"
OUT_DIR="$BUILD_DIR/shots"
CFG_DIR="$BUILD_DIR/cfg"
BIN="$BUILD_DIR/desknx_host"
LOG="$BUILD_DIR/test.log"
BUILD_LOG="$BUILD_DIR/build.log"
mkdir -p "$BUILD_DIR"
rm -rf "$OUT_DIR" "$CFG_DIR" "$LOG" "$BUILD_LOG"

BUILD_ID="$(git rev-parse --short HEAD 2>/dev/null || echo local)"
CXX="${CXX:-g++}"

SOURCES=(
  source/gfx.cpp source/text.cpp source/icons.cpp source/theme.cpp source/config.cpp
  source/sgdb_parse.cpp source/app.cpp source/app_nav.cpp source/motion.cpp source/focus_nav.cpp
  source/tools_ui.cpp source/tools_render.cpp source/render_common.cpp source/render_desktop.cpp
  source/render_library.cpp source/render_settings.cpp source/render_overlays.cpp source/sgdb_ui.cpp
  source/profiles_ui.cpp source/stb_image_impl.cpp source/update_util.cpp source/update_ui.cpp
  source/lock_ui.cpp
  tools/host_platform.cpp tools/log_host.cpp tools/preview_main.cpp
)

CXXFLAGS=(-std=gnu++20 -O2 -fno-rtti -fno-exceptions -Wall -Wextra -Ivendor -Iinclude
          "-DDESKNX_BUILD_ID=\"$BUILD_ID\"")
if [[ "${SANITIZE:-0}" == "1" ]]; then
  CXXFLAGS=(-std=gnu++20 -O1 -g -fno-rtti -fno-exceptions -Wall -Wextra -fno-omit-frame-pointer
            -fsanitize=address,undefined -Ivendor -Iinclude "-DDESKNX_BUILD_ID=\"$BUILD_ID\"")
fi

echo "== building host harness (SANITIZE=${SANITIZE:-0}, build=$BUILD_ID) =="
if ! "$CXX" "${CXXFLAGS[@]}" "${SOURCES[@]}" -o "$BIN" >"$BUILD_LOG" 2>&1; then
  cat "$BUILD_LOG"
  exit 1
fi
if [[ -s "$BUILD_LOG" ]]; then
  cat "$BUILD_LOG"
fi

if [[ "${SANITIZE:-0}" == "1" ]]; then
  SCENARIOS=(selftest first rich edit launch library settings confirm dm themes profiles toolspec touchspec
             dndspec deskspec motionspec deletespec menuspec homespec upspec serialspec systemspec lockspec lifecycle
             stress parallax wallpapers fontspec honest corrupt)
  export ASAN_OPTIONS="detect_leaks=0:halt_on_error=1"
  export UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1"
else
  SCENARIOS=(selftest first rich edit launch library settings confirm dm themes profiles toolspec touchspec
             review dndspec deskspec motionspec deletespec menuspec homespec upspec serialspec systemspec lockspec
             lifecycle stress parallax wallpapers fontspec honest corrupt)
fi

echo "== running host scenarios: ${SCENARIOS[*]} =="
set +e
"$BIN" "$ROOT/romfs" "$OUT_DIR" "$CFG_DIR" "${SCENARIOS[@]}" >"$LOG" 2>&1
STATUS=$?
set -e
grep -E '^\[check\]|^\[(first|rich|edit_move|launch|library|settings|dm|profiles|toolspec|touchspec|dnd|wallpapers|fontspec|corrupt)' "$LOG" | tail -120 || true
if [[ $STATUS -ne 0 ]] || ! grep -q '^done failures=0$' "$LOG"; then
  echo "== HOST TESTS FAILED (exit=$STATUS) =="
  tail -80 "$LOG"
  exit 1
fi
echo "== host tests passed =="
