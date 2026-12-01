#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
output=$(realpath -m -- "${1:-$root/out/linux-release}")
dockerfile="$root/docker/Dockerfile.starfish-linux-release"
build_image=starfish-linux-release:18.04-build

mkdir -p -- "$output"
unset HTTP_PROXY HTTPS_PROXY ALL_PROXY http_proxy https_proxy all_proxy
docker_build=(
    docker build --platform linux/amd64
    --build-arg HTTP_PROXY= --build-arg HTTPS_PROXY= --build-arg ALL_PROXY=
    --build-arg http_proxy= --build-arg https_proxy= --build-arg all_proxy=
    -f "$dockerfile"
)
docker_run=(docker run --rm --init --platform linux/amd64 --network none --user "$(id -u):$(id -g)" -e HOME=/tmp)

"${docker_build[@]}" --target build -t "$build_image" "$root/docker"
"${docker_run[@]}" --mount "type=bind,src=$root,dst=/src,readonly" \
    --env CMAKE_BUILD_PARALLEL_LEVEL \
    --mount "type=bind,src=$output,dst=/out" "$build_image" bash -euc '
        cmake -S /src -B /out/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DBACKEND=glib_cairo_gl -DSHELL=x11 -DTARGETNAME=Starfish -DRUNTIME_ICU=0 \
            -DSTARFISH_CREATE_SOURCE_SYMLINK=OFF
        cmake --build /out/build --target starfish.executable
        python3 /src/tool/release/package_linux.py /out/build /out/starfish-linux-x64.zip
    '

smoke_test() {
    local version=$1 target=$2 mode=$3
    local image="starfish-linux-release:$version-$target"
    "${docker_build[@]}" --build-arg "UBUNTU_VERSION=$version" --target "$target" -t "$image" "$root/docker"
    "${docker_run[@]}" --mount "type=bind,src=$output,dst=/artifact,readonly" \
        --mount "type=bind,src=$root/tool/release/smoke_linux.sh,dst=/smoke.sh,readonly" \
        "$image" timeout 30s xvfb-run -s '-screen 0 1920x1080x24' -a \
        bash /smoke.sh /artifact/starfish-linux-x64.zip "$mode"
}

smoke_test 18.04 runtime x11
smoke_test 26.04 wayland xwayland

printf 'Linux ZIP: %s/starfish-linux-x64.zip\n' "$output"
