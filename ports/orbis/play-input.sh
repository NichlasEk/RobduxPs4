#!/usr/bin/env bash
# Local-only client assets; no account data or credentials accepted here.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
exec python3 ports/orbis/run-emulator.py \
  --emulator build/emulator-fd-build/shadps4 --probe client_probe \
  --client-library build/roblox-input/libroblox.so --client-jni-onload \
  --client-activity --client-apk build/roblox-input/candidate-0.apk \
  --client-settings build/roblox-input/client-settings.json \
  --client-direct-memory --client-gl-diagnostic gles3 \
  --client-android-api-diagnostic 26 --client-pad --visible \
  --client-session-dir "${XDG_STATE_HOME:-$HOME/.local/state}/robdux-ps4/session" \
  --client-observation-seconds 300 --timeout-seconds 420 "$@"
