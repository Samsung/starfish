#!/usr/bin/env bash
# Run from a trusted Starfish checkout. Builds a local image; never publishes it.
set -euo pipefail
if (( $# != 2 )); then
    printf 'Usage: %s <approved-base-image> <local-image-tag>\n' "$0" >&2
    exit 2
fi

root=$(git -C "$(dirname -- "$0")" rev-parse --show-toplevel)
revision=$(git -C "$root" rev-parse HEAD)
blink="$root/third_party/blink"
pin=$(git -C "$root" rev-parse "$revision:third_party/blink")
if [[ $(git -C "$blink" rev-parse --show-toplevel) != "$blink" ]] ||
   [[ $(git -C "$blink" rev-parse HEAD) != "$pin" ]]; then
    printf 'Check out the pinned Blink revision first: ./tool/blink/fetch.sh\n' >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
context="$work/context"
http_tree="$pin:third_party/blink/web_tests/http"
mkdir -p "$context/assets"
git -C "$root" archive "$revision:tool/cdp_test/blink_server" \
    Dockerfile httpd.conf health.php entrypoint.sh | tar -xf - -C "$context"

# A sparse checkout may lack assets outside its working tree. Fetch only the
# missing blobs for the pinned HTTP tree, in batches rather than one by one.
git -C "$blink" ls-tree -r "$http_tree" |
    awk '$2 == "blob" {print $3}' | sort -u > "$work/objects"
GIT_NO_LAZY_FETCH=1 git -C "$blink" cat-file --batch-check='%(objectname) %(objecttype)' \
    < "$work/objects" | awk '$2 == "missing" {print $1}' > "$work/missing"
split -l 128 "$work/missing" "$work/part-"
for part in "$work"/part-*; do
    [[ -s $part ]] || continue
    GIT_TERMINAL_PROMPT=0 git -C "$blink" -c credential.helper= \
        -c fetch.negotiationAlgorithm=noop fetch --no-tags --no-write-fetch-head \
        https://github.com/chromium/chromium.git --stdin < "$part"
done
GIT_NO_LAZY_FETCH=1 git -C "$blink" archive "$http_tree" |
    tar -xf - -C "$context/assets" --no-same-owner --no-same-permissions
printf '{"blink":"%s"}\n' "$pin" > "$context/blink-revision.json"
docker build --network none --pull=false --build-arg "BASE=$1" --tag "$2" "$context"
