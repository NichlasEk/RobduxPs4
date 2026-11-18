#!/usr/bin/env bash
# Local-only client assets; no account data or credentials accepted here.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
if [[ ${1:-} == --horse-trials ]]; then
  shift
  graphics=(--emulator build/emulator-fd-build/shadps4-buffer-fault-wide
    --build-dir build/orbis-loader-opt --client-gl-diagnostic gles3-integer-conversions
    --client-android-api-diagnostic 33 --client-cordial-identity-diagnostic 2.742.0.1059
    --client-external-data --client-horse-trials-profile
    --emulator-present-mode Fifo --emulator-vblank-hz 60
    --client-observation-seconds 900 --timeout-seconds 990)
else
  graphics=(--emulator build/emulator-fd-build/shadps4 --client-gl-diagnostic gles3
    --client-android-api-diagnostic 26 --client-observation-seconds 300 --timeout-seconds 420)
fi
exec python3 ports/orbis/run-emulator.py \
  "${graphics[@]}" --probe client_probe \
  --client-library build/roblox-input/libroblox.so --client-jni-onload \
  --client-activity --client-apk build/roblox-input/candidate-0.apk \
  --client-settings build/roblox-input/client-settings.json \
  --client-direct-memory \
  --client-pad --visible \
  --client-session-dir "${XDG_STATE_HOME:-$HOME/.local/state}/robdux-ps4/session" \
  "$@"
