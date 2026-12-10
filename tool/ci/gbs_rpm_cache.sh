#!/usr/bin/env bash
# gbs_rpm_cache.sh <restore|save> <gbs.conf> <profile> <arch>
#
# Caches GBS's downloaded build-root RPMs (~/GBS-ROOT/local/cache) on BART
# so a GBS build doesn't pull ~340 RPMs from download.tizen.org every run;
# those downloads were the source of the flutter port's flaky
# "read timeout" / "Connection reset by peer" failures.
#
# Stored next to the submodule caches under BART's starfish-ci-cache/
# folder (see lib_submodule_cache.sh), so cache_cleanup.yml's weekly wipe
# expires it too; the first build after the wipe repopulates it. The key
# covers the gbs config file, so a repo URL change starts a fresh entry.
#
# restore: a hit unpacks the cache; a miss leaves a marker so `save` knows
# to publish. save: only on a miss, and only after a successful build, so a
# half-downloaded set from a failed run is never published.
# Requires BART_API_KEY in the environment.
set -euo pipefail
LIB_DIR="$(cd "$(dirname "$0")" && pwd)"
# shellcheck source=lib_submodule_cache.sh
source "$LIB_DIR/lib_submodule_cache.sh"

op="$1" conf="$2" profile="$3" arch="$4"
local_dir="$HOME/GBS-ROOT/local"
key=$({ cat "$conf"; echo "$profile $arch"; } | sha256sum | cut -c1-16)
id=$(submodule_cache_id "gbs-rpm-${profile#profile.}-$arch" "$key")
miss_marker="$local_dir/.gbs-rpm-cache-miss"

case "$op" in
  restore)
    mkdir -p "$local_dir"
    if submodule_cache_exists "$id" cache.tar.gz; then
      tarball=$(mktemp)
      submodule_cache_fetch "$id" cache.tar.gz "$tarball"
      tar xzf "$tarball" -C "$local_dir"
      rm -f "$tarball"
      echo "GBS RPM cache hit: $id"
    else
      touch "$miss_marker"
      echo "GBS RPM cache miss: $id"
    fi
    ;;
  save)
    if [ ! -e "$miss_marker" ]; then
      exit 0
    fi
    if [ ! -d "$local_dir/cache" ]; then
      echo "::warning::No GBS RPM cache directory to publish for $id"
      exit 0
    fi
    tarball=$(mktemp)
    tar czf "$tarball" -C "$local_dir" cache
    submodule_cache_push "$id" "$tarball" cache.tar.gz
    rm -f "$tarball" "$miss_marker"
    echo "Published GBS RPM cache: $id"
    ;;
  *)
    echo "usage: $0 <restore|save> <gbs.conf> <profile> <arch>" >&2
    exit 1
    ;;
esac
