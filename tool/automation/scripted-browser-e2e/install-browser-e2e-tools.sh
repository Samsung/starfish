#!/usr/bin/env bash
set -euo pipefail

runtime="$RUNNER_TEMP/browser-e2e"
mkdir -p "$runtime"
# Use the same pinned Chrome as site_review.yml.
digest=321ed2403795c96cb742459037448a68bf9d87e08b7ef8c1ebf78f5b725ebbc9
mirror=https://bart.sec.samsung.net/artifactory/starfish-git-cache-service-generic-local/starfish-site-review/ubuntu24.04-amd64
cd "$runtime"
curl -fsS --retry 3 -H "X-JFrog-Art-Api: $BART_API_KEY" "$mirror/$digest/runtime.tar" -o runtime.tar
echo "$digest  runtime.tar" | sha256sum -c -
tar --wildcards -xf runtime.tar '*chrome.deb'
rm runtime.tar
apt-get update
apt-get install -y --no-install-recommends npm ./chrome.deb
npm install --prefix "$runtime" --ignore-scripts --no-audit --no-fund agent-browser@0.31.1
"$runtime/node_modules/.bin/agent-browser" --version
printf '%s\n' "$runtime/node_modules/.bin" >> "$GITHUB_PATH"

# The job container uses --user root. Chrome refuses to start as root
# with its sandbox enabled, so disable it for these local fixtures.
printf '%s\n' '#!/bin/sh' 'exec /usr/bin/google-chrome --no-sandbox "$@"' > "$runtime/chrome"
chmod +x "$runtime/chrome"

curl -fLsS --retry 3 \
    https://github.com/lightpanda-io/browser/releases/download/1.0.7/lightpanda-x86_64-linux \
    -o "$runtime/lightpanda"
echo '955491863b0eec8c92a2093697205d331a8944174965ba3f772c67492e3a4d16  '"$runtime/lightpanda" | sha256sum -c -
chmod +x "$runtime/lightpanda"
"$runtime/lightpanda" version
