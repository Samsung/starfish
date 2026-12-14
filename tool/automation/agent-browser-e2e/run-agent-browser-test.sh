#!/usr/bin/env bash
set -euo pipefail
if ! command -v python3 >/dev/null; then
    echo 'Python 3 is required. Install it and add python3 to PATH.' >&2
    exit 1
fi
exec python3 "$(dirname -- "${BASH_SOURCE[0]}")/run_native_e2e.py" "$@"
