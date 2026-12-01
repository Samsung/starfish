#!/usr/bin/env bash
set -euo pipefail

archive=$1
mode=$2
cd "$(mktemp -d)"
unzip -q "$archive"

if [[ "$mode" == xwayland ]]; then
    export XDG_RUNTIME_DIR="$PWD"
    weston --backend=headless --renderer=pixman --xwayland --socket=wayland-starfish \
        --idle-time=0 --log=weston.log &
    weston_pid=$!
    trap 'kill "$weston_pid" 2>/dev/null || true' EXIT
    display=
    for attempt in {1..50}; do
        if [[ -f weston.log ]]; then
            display=$(sed -n 's/.*xserver listening on display \(:[0-9][0-9]*\).*/\1/p' weston.log | tail -n 1)
        fi
        [[ -z "$display" ]] || break
        sleep 0.2
    done
    if [[ -z "$display" ]]; then
        cat weston.log >&2
        exit 1
    fi
    export DISPLAY="$display" WAYLAND_DISPLAY=wayland-starfish XDG_SESSION_TYPE=wayland
fi

cat > smoke.html <<'HTML'
<!doctype html>
<body style="background: lime">Starfish
<script>
requestAnimationFrame(() => requestAnimationFrame(() => console.log("Starfish release smoke passed")));
</script>
HTML

./starfish-linux-x64/bin/Starfish "$PWD/smoke.html" --disable-console --timeout=5 \
    2>&1 | tee smoke.log
grep -F "Starfish release smoke passed" smoke.log
