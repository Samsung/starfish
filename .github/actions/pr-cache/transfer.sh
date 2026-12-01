#!/usr/bin/env bash
set -euo pipefail

: "${BART_API_KEY:?BART_API_KEY is required for PR CI cache}"
[[ "${CACHE_PR:-}" =~ ^[1-9][0-9]*$ ]]
url="https://bart.sec.samsung.net/artifactory/starfish-git-cache-service-generic-local/starfish-pr-ci/pr-$CACHE_PR"
unset HTTP_PROXY HTTPS_PROXY ALL_PROXY http_proxy https_proxy all_proxy
bart=(curl --disable --silent --show-error --fail --retry 3 --retry-delay 2
      --header "X-JFrog-Art-Api: $BART_API_KEY")

if [[ "$CACHE_OPERATION" == delete ]]; then
    if status=$("${bart[@]}" --request DELETE --output /dev/null --write-out '%{http_code}' "$url/"); then
        printf 'Cleared CI cache for PR %s.\n' "$CACHE_PR"
    elif [[ "$status" != 404 ]]; then
        exit 1
    fi
    exit
fi

[[ "${GITHUB_RUN_ID:-}" =~ ^[1-9][0-9]*$ ]]
[[ "${CACHE_NAME:-}" =~ ^[A-Za-z0-9][A-Za-z0-9_-]*$ ]]
url="$url/$GITHUB_RUN_ID/$CACHE_NAME.tar.gz"
temp_dir=$(mktemp -d)
trap 'rm -rf -- "$temp_dir"' EXIT
archive="$temp_dir/cache.tar.gz"
cd "$GITHUB_WORKSPACE"

case "$CACHE_OPERATION" in
    save)
        shopt -s nullglob
        files=()
        while IFS= read -r pattern; do
            [[ -n "$pattern" ]] || continue
            # Treat each input line as one pattern, even if it contains spaces.
            IFS='' files+=( $pattern )
        done <<< "$CACHE_PATHS"
        existing=()
        for file in "${files[@]}"; do
            if [[ -e "$file" || -L "$file" ]]; then
                existing+=("$file")
            fi
        done
        if (( ${#existing[@]} == 0 )); then
            printf '::warning::No files found for PR cache entry %s.\n' "$CACHE_NAME"
            exit
        fi
        # GitHub artifacts omit Unix modes and dereference library symlinks.
        # Keep the build tree intact, including executable bits and symlinks.
        tar -czf "$archive" -- "${existing[@]}"
        if [[ "${RUNNER_OS:-}" == Windows ]]; then
            # Use the same HTTP client as the workflow's vcpkg BART cache.
            CACHE_ARCHIVE=$(cygpath -w "$archive") CACHE_URL="$url" \
                powershell.exe -NoLogo -NoProfile -NonInteractive \
                    -File "$(cygpath -w "$GITHUB_ACTION_PATH/upload.ps1")"
        else
            "${bart[@]}" --upload-file "$archive" --output /dev/null "$url"
        fi
        printf 'Saved PR CI cache entry %s for run %s.\n' "$CACHE_NAME" "$GITHUB_RUN_ID"
        ;;
    restore)
        "${bart[@]}" --output "$archive" "$url"
        tar -xzf "$archive" --no-same-owner
        printf 'Restored PR CI cache entry %s for run %s.\n' "$CACHE_NAME" "$GITHUB_RUN_ID"
        ;;
    *)
        printf 'Unsupported PR cache operation: %s\n' "$CACHE_OPERATION" >&2
        exit 1
        ;;
esac
