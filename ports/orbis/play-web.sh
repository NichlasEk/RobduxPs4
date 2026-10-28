#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
exec ports/orbis/play-input.sh --client-webbridge --firefox-webbridge "$@"
