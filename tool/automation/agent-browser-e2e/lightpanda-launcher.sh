#!/usr/bin/env bash
# Adapt the pinned upstream launcher to Lightpanda versions without --timeout.
set -euo pipefail
args=()
while (($#)); do
    if [[ $1 == --timeout ]]; then
        shift 2
    else
        args+=("$1")
        shift
    fi
done
exec "$STARFISH_E2E_LIGHTPANDA_BIN" "${args[@]}"
