#!/usr/bin/env python3
"""Stage a relocatable Starfish Linux ZIP inside the release build image."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


# Use the host loader, C/C++ runtime, graphics drivers and font configuration.
HOST_LIBRARY = re.compile(
    r"^(?:ld-linux[^.]*|lib(?:c|m|dl|pthread|rt|resolv|util|anl|nss_[^.]+|"
    r"fontconfig|freetype|expat|"
    r"gcc_s|stdc\+\+|GL[^.]*|EGL[^.]*|OpenGL|gbm|glapi|drm[^.]*|"
    r"wayland-[^.]*|X[^.]*|xcb[^.]*|xshmfence))\.so(?:\.|$)"
)
GLIBC_VERSION = re.compile(r"\bName: GLIBC_(\d+(?:\.\d+)+)\b")
# Cairo needs these XCB extension clients even on a minimal X11 runtime.
CAIRO_XCB_LIBRARIES = {"libxcb-render.so.0", "libxcb-shm.so.0"}


def command(*args, **kwargs):
    return subprocess.check_output([str(arg) for arg in args], universal_newlines=True, **kwargs)


def collect_libraries(build):
    libraries = {}
    env = dict(os.environ, LC_ALL="C", LD_LIBRARY_PATH=str(build / "lib"))
    visited = set()
    for library in sorted((build / "lib").glob("*.so*")):
        resolved = library.resolve(strict=True)
        if resolved in visited:
            continue
        visited.add(resolved)
        dynamic = command("readelf", "-dW", resolved)
        soname = re.search(r"\(SONAME\).*?\[([^\]]+)\]", dynamic)
        libraries[soname[1] if soname else resolved.name] = resolved

    for binary in [build / "bin" / "Starfish", *sorted(visited)]:
        for line in command("ldd", binary, env=env).splitlines():
            name, separator, value = line.strip().partition(" => ")
            if not separator:
                continue
            if value == "not found":
                raise RuntimeError("{}: missing {}".format(binary, name))
            if HOST_LIBRARY.match(name) and name not in CAIRO_XCB_LIBRARIES:
                continue
            if Path(name).name != name:
                raise RuntimeError("{}: non-relocatable dependency {}".format(binary, name))
            path = Path(value.rsplit(" (", 1)[0])
            previous = libraries.setdefault(name, path)
            if previous.resolve() != path.resolve():
                raise RuntimeError("Conflicting copies of {}: {} and {}".format(name, previous, path))
    return libraries


def stage_elf(source, target, runpath):
    versions = GLIBC_VERSION.findall(command("readelf", "--version-info", source))
    if any(tuple(map(int, version.split("."))) > (2, 27) for version in versions):
        raise RuntimeError("{} requires glibc newer than 2.27".format(source))
    shutil.copy2(str(source), str(target))
    subprocess.check_call(["strip", "--strip-debug", str(target)])
    subprocess.check_call(["patchelf", "--set-rpath", runpath, str(target)])


def copy_package_license(library, licenses):
    owner = subprocess.run(
        ["dpkg-query", "-S", str(library)],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        universal_newlines=True,
    )
    if owner.returncode == 0:
        package = owner.stdout.split(": ", 1)[0].split(":", 1)[0]
        notice = Path("/usr/share/doc") / package / "copyright"
        if notice.is_file():
            shutil.copy2(str(notice), str(licenses / (package + ".copyright")))


def copy_source_licenses(source, licenses):
    for license_file in sorted(source.glob("LICENSE.*")):
        shutil.copy2(str(license_file), str(licenses / license_file.name))
    for name in ("clipper", "escargot", "libtuv", "libwebsockets", "nanomsg",
                 "openssl", "skia_matrix", "webm"):
        for notice in sorted((source / "third_party" / name).iterdir()):
            if notice.is_file() and notice.name.lower().startswith(("license", "copying")):
                destination = licenses / name
                destination.mkdir(exist_ok=True)
                shutil.copy2(str(notice), str(destination / notice.name))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build = args.build.resolve()
    output = args.output.resolve()
    source = Path(__file__).resolve().parents[2]

    with tempfile.TemporaryDirectory(dir=str(output.parent)) as staging:
        root = Path(staging) / "starfish-linux-x64"
        for directory in ("bin", "lib", "licenses"):
            (root / directory).mkdir(parents=True)
        stage_elf(build / "bin" / "Starfish", root / "bin" / "Starfish", "$ORIGIN/../lib")
        for name, library in sorted(collect_libraries(build).items()):
            stage_elf(library, root / "lib" / name, "$ORIGIN")
            copy_package_license(library, root / "licenses")
        copy_source_licenses(source, root / "licenses")
        archive = shutil.make_archive(str(Path(staging) / "release"), "zip", staging, root.name)
        os.replace(archive, str(output))


if __name__ == "__main__":
    main()
