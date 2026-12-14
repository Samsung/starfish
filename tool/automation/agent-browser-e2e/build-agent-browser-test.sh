#!/usr/bin/env bash
# Print the built native test executable path to stdout.
set -euo pipefail
harness=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
output="$harness/../../../out/agent-browser-e2e"
source_dir=
locked=(--locked)
while (($#)); do
    case $1 in
        --source) source_dir=${2:?}; shift 2 ;;
        --output) output=${2:?}; shift 2 ;;
        --offline) locked+=(--offline); shift ;;
        --help|-h)
            echo "Usage: $0 [--source PATH] [--output PATH] [--offline]"
            exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done

if ! cargo --version >/dev/null 2>&1 || ! rustc --version >/dev/null 2>&1; then
    echo 'Rust build environment is missing. Install a stable Rust toolchain via https://rustup.rs/ and add cargo and rustc to PATH.' >&2
    exit 1
fi
if ! command -v cc >/dev/null; then
    echo 'C compiler/linker is missing. Install build-essential on Debian or Ubuntu, or the equivalent package on your system.' >&2
    exit 1
fi

revision=$(< "$harness/revision")
mkdir -p -- "$output"
output=$(cd -- "$output" && pwd)
if [[ -z $source_dir ]]; then
    source_dir="$output/source"
    if [[ ! -d $source_dir/.git ]]; then
        if [[ ${#locked[@]} -gt 1 ]]; then
            echo "No cached source in $source_dir; run without --offline first." >&2
            exit 1
        fi
        scratch=$(mktemp -d "$output/.source.XXXXXX")
        trap 'rm -rf -- "$scratch"' EXIT
        git -C "$scratch" init -q
        git -C "$scratch" fetch --depth 1 https://github.com/vercel-labs/agent-browser.git "$revision" >&2
        git -C "$scratch" checkout --detach -q FETCH_HEAD
        mv -T -- "$scratch" "$source_dir"
    fi
fi
if [[ $(git -C "$source_dir" rev-parse HEAD) != "$revision" ]] ||
        [[ -n $(git -C "$source_dir" status --porcelain --untracked-files=no) ]]; then
    echo "Expected a clean agent-browser checkout at $revision: $source_dir" >&2
    exit 1
fi
source_dir=$(cd -- "$source_dir" && pwd)

echo "Building agent-browser native E2E at $revision" >&2
CARGO_TARGET_DIR="$output/cargo" CARGO_TERM_COLOR=never \
CARGO_PROFILE_TEST_DEBUG=${CARGO_PROFILE_TEST_DEBUG:-0} \
CARGO_INCREMENTAL=${CARGO_INCREMENTAL:-0} \
    cargo test --manifest-path "$source_dir/cli/Cargo.toml" "${locked[@]}" \
        --bin agent-browser --no-run --message-format=json-render-diagnostics |
    python3 -c '
import json
import sys

executables = []
for line in sys.stdin:
    item = json.loads(line)
    if (item.get("reason") == "compiler-artifact" and item.get("executable")
            and item["target"]["name"] == "agent-browser" and item["profile"]["test"]):
        executables.append(item["executable"])
if len(executables) != 1:
    sys.exit("Cargo did not report one native E2E test binary")
print(executables[0])
'
