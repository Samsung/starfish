#!/usr/bin/env bash
set -euo pipefail
revision=8dcb98e52a1d1d02dce9249e5ab15bae8121c666
upstream="https://huggingface.co/unsloth/Qwen3-VL-2B-Instruct-GGUF/resolve/$revision"
mirror="https://bart.sec.samsung.net/artifactory/starfish-git-cache-service-generic-local/starfish-models/Qwen3-VL-2B-Instruct-GGUF/$revision"
mkdir -p "$RUNNER_TEMP/site-weights"
cd "$RUNNER_TEMP/site-weights"
auth=(-H "X-JFrog-Art-Api: ${BART_API_KEY:?}")
fetch() {
  local file=$1 checksum=$2 status
  status=$(curl -sS --retry 2 "${auth[@]}" -w '%{http_code}' -o "$file" "$mirror/$file")
  case "$status" in
    200) ;;
    404)
      curl -fLsS --retry 3 --retry-all-errors "$upstream/$file" -o "$file"
      ;;
    *) echo "BART returned HTTP $status for $file" >&2; return 1 ;;
  esac
  echo "$checksum  $file" | sha256sum -c -
  if [[ $status == 404 ]]; then
    curl -fsS --retry 2 "${auth[@]}" -H "X-Checksum-Sha256: $checksum" \
      -T "$file" "$mirror/$file" -o /dev/null
  fi
}
fetch Qwen3-VL-2B-Instruct-Q4_K_M.gguf 858fcf2a39dc73b26dd86592cb0a5f949b59d1edb365d1dea98e46b02e955e56
fetch mmproj-F16.gguf cd5a851d3928697fa1bd76d459d2cc409b6cf40c9d9682b2f5c8e7c6a9f9630f
