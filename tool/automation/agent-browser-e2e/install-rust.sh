#!/usr/bin/env bash
set -euo pipefail

runtime="$RUNNER_TEMP/agent-browser-native-e2e"
mkdir -p "$runtime"
export CARGO_HOME="$runtime/cargo-home" RUSTUP_HOME="$runtime/rustup-home"
curl -fLsS --retry 3 --max-time 90 \
    https://static.rust-lang.org/rustup/archive/1.29.0/x86_64-unknown-linux-gnu/rustup-init \
    -o "$runtime/rustup-init"
printf '%s  %s\n' 4acc9acc76d5079515b46346a485974457b5a79893cfb01112423c89aeb5aa10 \
    "$runtime/rustup-init" | sha256sum -c -
chmod +x "$runtime/rustup-init"
"$runtime/rustup-init" -y --no-modify-path --profile minimal --default-toolchain 1.96.0
"$CARGO_HOME/bin/rustc" --version
printf '%s\n' "CARGO_HOME=$CARGO_HOME" "RUSTUP_HOME=$RUSTUP_HOME" >> "$GITHUB_ENV"
printf '%s\n' "$CARGO_HOME/bin" >> "$GITHUB_PATH"
