# Starfish
## Abstract
Starfish is a lightweight Web browser engine for TV, common and headless devices.

## Supported Platforms
The following platforms are supported.

* Ubuntu 24.04 / 22.04 (x64 native, and aarch64 / armhf / x86 cross builds)
* Tizen
* Windows
* Android

## Binding generation

IDL parsing and binding template rendering use up to 16 Python worker
processes, limited by the CPU count available to the build. Pass
`-DSTARFISH_BINDING_JOBS=N` to CMake or `--jobs N` to the generator to override
the count. Use `N=1` for serial generation. ARM Tizen builds run the workers
as independent subprocesses so that builds under QEMU user mode avoid the
process pool's shared semaphores.

## How to Compile: Ubuntu

### Install required packages

```sh
# Verified on Ubuntu 24.04 (noble).
sudo apt-get update
sudo apt-get install -y \
    build-essential cmake ninja-build pkg-config git \
    autoconf automake libtool patch patchelf clang-format \
    python3 python3-jinja2 \
    libglib2.0-dev libcairo2-dev libfreetype-dev libfontconfig-dev libharfbuzz-dev \
    libx11-dev libxext-dev libxrender-dev libxi-dev \
    libegl-dev libgles-dev libgl1-mesa-dev \
    libpng-dev libturbojpeg0-dev libjpeg-dev libgif-dev libwebp-dev \
    libcurl4-openssl-dev libssl-dev libicu-dev libcap-dev libasound2-dev zlib1g-dev \
    fonts-dejavu-core fonts-liberation

# optional for zeromq.
sudo apt-get install -y asciidoc xmlto
```

> Notes for newer Ubuntu (22.04+):
> * `Jinja2` is installed via the distro package `python3-jinja2` (the old `python-pip` / `pip install Jinja2` no longer applies).
> * `libfreetype-dev` / `libfontconfig-dev` are the current names (the `*6-dev` / `*1-dev` variants are transitional).
> * `libegl-dev` / `libgles-dev` replace the old `libegl1-mesa-dev` / `libgles2-mesa-dev`.
> * For `-DUSE_FFMPEG_MEDIA_PLAYER=1`, also install `libavcodec-dev`,
>   `libavformat-dev`, `libavutil-dev`, `libswscale-dev`, and
>   `libswresample-dev`.

### Download Starfish and compile third party libraries

```sh
git clone git@github.sec.samsung.net:lws/starfish.git
cd starfish
git submodule init
git submodule update
```

### Compile Starfish

```sh
cmake -Bout/release -DCMAKE_BUILD_TYPE=Release -DBACKEND=glib_cairo_gl -DSHELL=x11 -DTARGETNAME=Starfish -G Ninja
ninja -C out/release starfish.executable
```

> Note: JS bindings for spec-defined interfaces are generated from `src/**/*.idl`
> at cmake configure time (see `build/binding.cmake`). After adding, editing or
> deleting any `.idl`, re-run the cmake command above — an incremental `ninja`
> alone will not regenerate the bindings.

#### Build targets

* starfish.executable
  Build Starfish as an executable
```sh
ninja starfish.executable
```
* starfish.shared_library
  Build Starfish as a shared library (i.e., liblightweight-web-engine.so)
```sh
ninja starfish.shared_library
```
* starfish.static_library
  Build Starfish as a static library (i.e., liblightweight-web-engine.a)
```sh
ninja starfish.static_library
```

#### Implementation library lifetime

With `ENABLE_DYNAMIC_LOADER=1`, public `LWE::LWE::Finalize()` finalizes the
engine, releases its loop and retained GC runtime on their owning thread,
and joins any dedicated thread (including TLS destructors) before calling
`dlclose()` on the implementation. The next `Initialize()` loads a fresh impl
and starts a new thread when separate-thread mode is used. Repeated loader
loads are idempotent, so they do not accumulate `dlopen()` references.

Before `Finalize()`, destroy all WebViews/containers and other engine-backed
API objects, and stop API calls and callbacks on other threads. With a
host-owned thread, call `Initialize()` and `Finalize()` on that same thread;
terminal GC cleanup lets it remain alive across unload/reload. A legacy impl
without the shutdown export stays loaded for compatibility.

The caller may unload the API SO itself after `Finalize()` only when
`LWE::LWE::CanUnload()` returns `true`, and no API objects or calls remain.
This query is also true before the first initialization. It returns `false`
when the impl is retained or dynamic loading is disabled. Keep the API SO
loaded in those cases. No thread shutdown/join happens from an SO destructor
under the dynamic loader's lock.

Actual unmapping requires the last reference to each SO to be released.
Additional `dlopen()` handles or host libraries linked against these SOs
keep them resident; the unload regression driver links neither layer.
Dedicated workers are owned by their execution context: discarding a
document terminates and joins its workers, including nested workers, before
releasing the script realm and the shared Escargot platform. Shutdown waits
for running JavaScript to return naturally; it never forcibly cancels a
worker thread. A non-yielding script can therefore block shutdown indefinitely,
keeping the runtime and implementation SO alive until the thread exits.

Direct impl users still call `LWEDelegate_LWE_Finalize()` followed by
`LWEDelegate_LWE_ShutdownForUnload()` before `dlclose()`. The direct impl
`Finalize()` preserves its thread; the explicit shutdown is terminal and
must be followed by actual unloading before another `Initialize()`, since
its globals can still refer to the old thread's GC heap. Shutdown returns
`false` if the engine is initialized, the caller is the dedicated LWE thread
itself, or a host-thread instance is shut down from a different thread.
Repeated shutdown is safe. Terminal shutdown calls Escargot's
`Globals::destroyRuntimeForSharedLibraryUnload()` on its lifecycle thread;
ordinary impl `Finalize()` intentionally retains the GC runtime so cached
static/TLS descriptors remain valid for reinitialization in the same mapping.

#### Build options

The following build options are supported when generating ninja script using cmake.
Default values are in **bold**.

* -DCMAKE_SYSTEM_NAME=[ **(native)** | Tizen | Windows ]<br>
  Compile Starfish for either Linux (leave unset, CMake auto-detects it natively),
  Tizen, or Windows platform
* -DCMAKE_BUILD_TYPE=[ Debug | **Release** ]<br>
  Compile Starfish for either release or debug mode
* -DBACKEND=[ **glib_cairo_gl** | uv_cairo_gl | glib_headless ]<br>
  Use either cairo or cairo_gl as the backend graphics library.
  `glib_headless` links neither and never paints or composites, so no
  layer buffers are allocated and embedder `OnRendered` callbacks never
  fire. By default it measures text as font size times length and loads
  no images; see `-DHEADLESS_ACCURATE_LAYOUT`.
* -DHEADLESS_ACCURATE_LAYOUT=[ **0** | 1 ]<br>
  With `-DBACKEND=glib_headless`, lay out text with real font metrics and
  images with their real intrinsic sizes. Needs freetype2, fontconfig,
  harfbuzz, libpng, libjpeg, giflib and libwebp, and costs the memory of
  the font and image header caches.
* -DCMAKE_SYSTEM_PROCESSOR=[ **x86_64** | aarch64 | arm | x86 ]<br>
  Target architecture. Native `x86_64` needs no flag; `aarch64` / `arm` (armhf) / `x86` (i386) are
  cross targets (see "How to Cross-Compile: Linux").
* -DLTO=[ **0** | 1 ]<br>
  Enable complier link time optimization
* -DENABLE_DEBUGGER=[ **0** | 1 ]<br>
  Enable debugger
* -DENABLE_LEGACY_TOUCH_EVENT_APIS=[ **0** | 1 ]<br>
  Expose the legacy `ontouchstart`, `ontouchend`, `ontouchmove`, and
  `ontouchcancel` attributes on `GlobalEventHandlers` (`Window`, `Document`,
  `HTMLElement`) and `Document.createEvent("TouchEvent")` per the Touch Events
  "expose legacy touch event APIs" flag. Defaults to **0** so pointer-driven
  content is not steered onto touch-only handlers; `TouchEvent` via
  `addEventListener`, `PointerEvent`, and `navigator.maxTouchPoints` remain
  enabled either way.
* -DTARGETNAME=[ Starfish | **lightweight-web-engine** ]<br>
  Define target output name
* -DCOVERAGE=[ **0** | 1 ]<br>
  Enable coverage measurements with gcov
* -DSHELL=[ **x11** | glib_headless ]<br>
  Create an executable build target.
* -DSTARFISH_SHELL_BROWSER=[ **OFF** | ON ]<br>
  Build the tabbed browser mode (`Starfish browser`), a development test
  bed for multi-view embedding, into the shell. Needs
  -DBACKEND=glib_cairo_gl and either -DSHELL=x11 or -DSHELL=tcore_wl.
  The `tcore_wl` variant requires Tizen 11 or later. The x64 CI builds
  the X11 variant.
* -DSTARFISH_DEVTOOLS=[ **OFF** | ON ]<br>
  Enable the Lit panel framework for F12. Requires
  `-DSTARFISH_SHELL_BROWSER=ON`. The build uses host Node.js 18 or
  newer and npm (tested with Node.js 22), or a matching prebuilt
  `-DSTARFISH_DEVTOOLS_BUNDLE=/absolute/path/to/devtools.js`.
  Neither tool is needed on the target device.
* -DCLI=[ **0** | 1 ]<br>
  Build the CLI on Linux. Requires a shell executable and
  -DSTARFISH_ENABLE_CDP=1.
* -DWEBAUDIO=[ 0 | 1 ]<br>
  Enable Web Audio. It is on by default on Linux x86_64 and in Windows builds
  with the FFmpeg multimedia backend. Windows supports opting out with 0.
  On Tizen it needs capi-media-audio-io, capi-media-sound-manager and
  platform FFmpeg (libavcodec, libavutil) for compressed `decodeAudioData()`.
  Starfish handles container parsing and PCM conversion internally on Tizen.
* -DAUDIO_WORKLET=[ **0** | 1 ]<br>
  Enable AudioWorklet (`Worklet`, `AudioWorklet` and the worklet global
  scope). Needs Web Audio. A context creates its worklet realm only when a
  page adds a module or reads `audioWorklet.port`. CI builds with it.
* -DUSE_FFMPEG_MEDIA_PLAYER=[ **0** | 1 ]<br>
  Use the common FFmpeg software media player. The default is `1` on Windows
  and `0` on Linux. Linux also enables Web Audio compressed `decodeAudioData()`
  and needs the FFmpeg development packages listed above. Windows installs
  the pinned LGPL shared prebuilt package through vcpkg. CI's Linux x64 jobs
  build with it, so the test lists expect real video frames: measure them on
  a build with this option.

### Directory Structure
Starfish is compiled to ``out/release`` (or ``out/debug``) directory.
The structure is as follows.

```
out
  + release
    + bin/lightweight-web-engine    // Starfish binary
    + lib                           // contains shared libraries that Starfish needs
```

### How to run
```sh
./out/release/lightweight-web-engine 'html/file/path'
```

The MiniBrowser and tabbed browser accept two proxy options:

```sh
./out/release/lightweight-web-engine https://example.com --proxy-from-env
./out/release/lightweight-web-engine https://example.com --proxy=http://proxy.example.com:8080
```

`--proxy-from-env` uses the first nonempty value from `https_proxy`,
`HTTPS_PROXY`, `http_proxy`, `HTTP_PROXY`, `all_proxy`, or `ALL_PROXY`, in
that order. A nonempty `--proxy=<URL>` takes precedence regardless of
argument order. With either option, the product HTTP loader applies the
selected URL to all HTTP and HTTPS destinations, including loopback, and
ignores `no_proxy` and `NO_PROXY`. Without either option, the shell uses
the engine's default proxy behavior.

A shell built with `-DSTARFISH_SHELL_BROWSER=ON` also starts as a small
tabbed browser. It is a test bed for embedding the engine in a browser
(several views, host-side compositing and input routing), not a product:

```sh
./out/release/lightweight-web-engine browser [URL...] [options]
```

The default F12 console works without Node.js or npm. To build the
optional panel framework on Linux, run these commands from the project
root. The first build needs access to the npm registry or a populated
npm cache. CMake runs `npm ci` with the checked-in lockfile in the build
directory. The `browser-devtools` target builds just the frontend.

```sh
cmake -S . -B out/browser -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DBACKEND=glib_cairo_gl -DSHELL=x11 \
    -DSTARFISH_SHELL_BROWSER=ON -DSTARFISH_DEVTOOLS=ON
cmake --build out/browser --target starfish.executable
./out/browser/bin/lightweight-web-engine browser https://example.com
```

Press F12 to see the Console tab. The staged UI is in
`out/browser/browser-ui/`. See the [Browser Mode guide](src/shell/browser/README.md#optional-devtools-build)
for offline builds, Tizen packaging and tests.

In this mode the shell owns the window and its input, and each page is an
`LWE::WebContainer` that renders into a texture the shell composites
(`src/shell/browser`; its `README.md` describes the structure). Each URL
opens in its own tab. The options of the
plain shell apply (`--width`, `--height`, `--timeout`, `--storage-dir`,
`--hide-window`, `--screen-shot`, ...), plus:

* `--no-ui`: no tab strip or toolbar; the page fills the window. Meant for
  test runners.
* `--ui-dir=<path>`: where to read the tab strip and console panel pages
  from. The default is `src/shell/browser/ui` of the source tree the
  binary was built in, read at run time, so an edit there needs no
  rebuild.

| Key | Action |
|---|---|
| Ctrl+T | Open a tab |
| Ctrl+W | Close the active tab; closing the last one exits |
| Ctrl+Tab, Ctrl+PageDown | Next tab |
| Ctrl+Shift+Tab, Ctrl+PageUp | Previous tab |
| Ctrl+L | Move to the address bar |
| F12 | Open or close the console panel: the console messages of the active tab's page, and a line to run script in it |

Add `--headless` to run without a window, display or GPU: layout,
scripting, input, accessibility and CDP work, but nothing is painted (see
the Painting row in `docs/Spec.md`). The x11, ecore and tcore_wl shells
support it; the efl and x11_webcontainer shells need a display for their
window and start windowed. Embedders pass `LWE::InitializeOption::Headless`
to `LWE::Initialize` and create views with
`LWE::WebContainer::CreateHeadless`. The LWE CLI always starts the engine
this way, so on the x11 shell it needs no display.

### Continuous Linux x64 ZIP

The desktop release workflow builds `starfish-linux-x64.zip` on pushes to
`main` and on manual runs. Download the ZIP from the workflow's
`starfish-linux-x64` artifact. The X11 shell is built in Ubuntu 18.04,
and the extracted ZIP is exercised under X11 on 18.04 and under Weston
with XWayland on 26.04.

The workflow on `main` publishes the ZIP to the
[`continuous-linux` release in `lws/starfish`](https://github.sec.samsung.net/lws/starfish/releases/tag/continuous-linux)
and mirrors it to the
[`continuous-linux` release in `Samsung/starfish`](https://github.com/Samsung/starfish/releases/tag/continuous-linux).

Build the same ZIP locally with Docker from an initialized checkout.

```sh
bash tool/release/build_linux.sh
```

The container build uses `-DSTARFISH_CREATE_SOURCE_SYMLINK=OFF` so that it can
build from a read-only source tree.

The archive is written to `out/linux-release/starfish-linux-x64.zip`. Unzip
it and launch it from an Ubuntu desktop session.

```sh
unzip starfish-linux-x64.zip
./starfish-linux-x64/bin/Starfish /absolute/path/to/page.html
```

The ZIP includes Starfish's application libraries. The desktop supplies the X11
display (XWayland on Wayland), EGL/GLES libraries, graphics drivers and
Fontconfig with system fonts.

## YouTube playback checks

The x64 PR workflow publishes Chrome and Starfish screenshots of YouTube,
including a watch page. For local video and audio verification, run
`tool/ci/test_youtube_playback.py` on an x64 Linux or Windows host that can
reach YouTube, its API and the googlevideo.com media hosts.

Windows CI builds x64 with Visual Studio and checks Debug and Release.
Windows screenshot checks verify painted fills, embedded PNGs and text
without playing media or accessing external hosts. FFmpeg/MP4 smoke execution
and progressive/media playback probes are removed from Windows CI; their
local test tools remain.

Build the browser for the local playback probe with `-DUSE_FFMPEG_MEDIA_PLAYER=1` and
`-DSTARFISH_MEDIA_PLAYBACK_TEST=ON`. This option defaults **off** and must
not be enabled in shipped builds. It compiles in sampled video upload
fingerprints and a paced PCM sink, so a CI VM needs no physical speaker.
This CI-only build also skips browser TLS certificate verification; ordinary
builds retain their existing platform TLS defaults.
The PCM sink verifies decoded audio, volume and the writer queue; hardware
WASAPI/PulseAudio endpoints are checked separately by the existing local
media tests. No environment-variable switch enables this instrumentation.

Install Pillow (`python -m pip install Pillow`, or `python3-pil` on Ubuntu).
The script serves the checked-in local HTML over a temporary loopback HTTP
port because the YouTube embedded player requires an HTTP Referer. It
passes `--disable-web-security` explicitly. The configured proxy is used for
external requests. The Linux example passes `--ignore-certificate-errors`
for the Python network preflight, matching the instrumented browser.

```sh
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/ci/test_youtube_playback.py --browser out/youtube/bin/lightweight-web-engine --expected-bits 64 --ignore-certificate-errors --output youtube-linux-x64
```

The harness also supports manual Windows validation with an instrumented
build on a desktop that can reach YouTube:

```bat
python tool\ci\test_youtube_playback.py --browser build\windows-x64\Release\StarfishShell.exe --expected-bits 64 --output youtube-x64
```

Passing requires at least 18 seconds of unmuted playback, 90 uploaded video
frames with at least 30 distinct pixel fingerprints, non-silent PCM, and
a nonblank, nonuniform captured video region. Network/player errors, absent
instrumentation, frozen/blank video and silent audio fail the check. Results
include `summary.json`, `browser.log` and `screenshot.png` in `--output`.

## How to Cross-Compile: Linux (aarch64 / armhf / x86)

Cross builds target other Linux architectures (e.g. Raspberry Pi 5 = aarch64) from
an x64 host. The key requirement is that **the cross toolchain's glibc must be the
same or newer than the target's glibc** — otherwise linking against a target sysroot
fails with errors like `undefined reference to '...@GLIBC_2.3x'`. Ubuntu 24.04 (noble)
ships cross gcc-13 with glibc 2.39, which matches a noble (RPi5) sysroot.

### Option A: Docker (recommended)

A ready-to-use image bakes in all the cross toolchains and target sysroots under
`/opt/sysroot/{aarch64,arm,x86}`. See [`Dockerfile.starfish`](Dockerfile.starfish),
[`mk-sysroot.sh`](mk-sysroot.sh) and [`build_starfish_docker.sh`](build_starfish_docker.sh).

```sh
# Build the image once (or pull the pre-built one)
DOCKER_BUILDKIT=1 docker build -f Dockerfile.starfish -t starfish-cross-build:24.04 .

# Build for a target (writes to build/out_rpi5, build/out_linux_arm, build/out_linux_x86)
./build_starfish_docker.sh aarch64        # RPi5
./build_starfish_docker.sh arm32
./build_starfish_docker.sh x86
./build_starfish_docker.sh all            # native + all three
```

### Option B: Manual (host toolchain + sysroot)

1. Install the cross toolchain and create a target sysroot (multiarch dev libs):

```sh
# aarch64 example
sudo apt-get install -y gcc-aarch64-linux-gnu g++-aarch64-linux-gnu
# A sysroot can be built with mk-sysroot.sh, debootstrap, or copied from the device.
# It must contain the target dev libraries listed in the "Install required packages"
# section above (cairo, glib, egl/glesv2, x11, turbojpeg, curl, cap, ...).
```

2. Point the build at the sysroot via env vars + CMake (`SYSROOT` = path to the sysroot):

```sh
export SYSROOT=/opt/sysroot/aarch64
export T=aarch64-linux-gnu                       # arm-linux-gnueabihf | i386-linux-gnu
export CC=$T-gcc CXX=$T-g++ AR=$T-ar RANLIB=$T-ranlib STRIP=$T-strip
export CFLAGS="--sysroot=$SYSROOT -I$SYSROOT/usr/lib/$T/glib-2.0/include -I$SYSROOT/usr/include/$T"
export CXXFLAGS="$CFLAGS"
export LDFLAGS="--sysroot=$SYSROOT"
export PKG_CONFIG_LIBDIR="$SYSROOT/usr/lib/$T/pkgconfig:$SYSROOT/usr/share/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="$SYSROOT"

cmake CMakeLists.txt -G Ninja -Bout/rpi5 -DTARGETNAME=Starfish \
  -DCMAKE_BUILD_TYPE=Release -DBACKEND=glib_cairo_gl -DSHELL=x11 -DWEBGL=0 \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
  -DCMAKE_C_COMPILER=$T-gcc -DCMAKE_CXX_COMPILER=$T-g++ \
  -DCMAKE_SYSROOT=$SYSROOT -DCMAKE_FIND_ROOT_PATH=$SYSROOT \
  -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
  -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
  -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY
ninja -C out/rpi5 starfish.executable
```

`CMAKE_SYSTEM_PROCESSOR` values per target: `aarch64`, `arm` (armhf, also add `-msse2`-free
default flags), `x86` (i386, compiler `i686-linux-gnu-gcc`, add `-msse2`). `cmake.sh` contains the
canonical per-target env blocks.

## How to Compile: Tizen
### GBS Build

Get ``gbs-conf``
```sh
git clone https://github.sec.samsung.net/TizenPM/gbs-conf.git
vi gbs-conf/gbs.conf
# fill out 'user' and 'passwd'
```

Build Starfish
```
cd starfish
gbs -c ../gbs-conf/gbs.conf build -A armv7l -P profile.50std  --incremental --include-all
```

For RPM builds, `BUILD_TCORE_ENABLE` and `BUILD_EFL_DISABLE` are 0/1 RPM
macros. Set either to 1 with GBS `--define` to select the tcore Wayland and
headless shells, including on Tizen 10.1. When unspecified,
`BUILD_TCORE_ENABLE` defaults to 1 on Tizen 11 and later and 0 on older
versions; `BUILD_EFL_DISABLE` defaults to 0. If both are 0, EFL is selected.
For direct CMake builds on Tizen, set `-DTIZEN_TCORE=1` to use tcore platform
handles independently of the shell; it defaults to 0.

GBS/RPM builds (including release CI) use Unix Makefiles and Make on Tizen
5.0/5.5 to avoid a legacy Ninja process-spawn failure during linking. Other
Tizen versions use Ninja. Make uses the RPM buildroot's parallel job settings.
When switching an existing incremental Tizen 5 build from Ninja, use a fresh
build directory and re-run configuration; CMake cannot switch generators in
an existing build directory.

To override the binding worker count in GBS, pass
`--define 'extra_cmake_options -DSTARFISH_BINDING_JOBS=N'`.

On Tizen 7.0 and later, ARMv7l GBS profiles that provide
`%en_speedpython` use the host-native Python accelerator for binding
generation.

The following build options are supported when building RPMs.
Default values are in **bold**.

* --define 'build_profile [ tv | common | headless | **all** ]'<br>
  Genereate RPMs for TV, common and headless platforms.
* --define 'enable_webaudio [ 0 | 1 ]'<br>
  Build with Web Audio (`-DWEBAUDIO=1`). Defaults to **1** for `prod_tv` on
  Tizen 8 or higher, **0** otherwise.
* --define 'enable_wasm [ 0 | 1 ]'<br>
  Build `prod_tv` with WebAssembly (`-DENABLE_WASM=1`). Defaults to **1**.
* --define 'enable_webgl [ 0 | 1 ]'<br>
  Build with WebGL (`-DWEBGL=1`). Defaults to **1** for `prod_tv`, and for
  the other non-headless profiles on Tizen 9 or higher.
* --define 'enable_esplusplayer [ 0 | 1 ]'<br>
  Use the esplusplayer MSE backend (`-DENABLE_ESPLUSPLAYER=1`). Defaults to
  **1** for `common` on Tizen 10 or higher and `prod_tv` on Tizen 6.5 or
  higher, **0** otherwise.

The Flutter port PR workflow builds the Tizen 6.0 x86_64 emulator and armv7l
device profiles. Its manual release workflow also builds the i586 emulator
and aarch64 device profiles and uploads the libraries for all four targets.

### How to Compile: Windows x86/x64

Windows supports Intel x86 and x64 only. ARM/ARM64 is intentionally rejected.

On a Windows 10/11 host, install the matching MSVC Build Tools and Windows SDK,
CMake 3.18 or newer, Ninja, Python 3 with Jinja2 and ply, and vcpkg. Run the
appropriate Visual Studio Native Tools Command Prompt first: CMake coordinates
the build, while MSVC supplies the compiler and Windows SDK.

vcpkg works like a native package manager in manifest mode. The first CMake
configure installs the dependencies in `vcpkg.json` at the registry baseline
pinned by `vcpkg-configuration.json`. That same file registers
`vcpkg/ports-public` as an overlay, so the repository's patched ports (cairo,
libwebsockets) are picked up by every build -- native or Docker -- without a
command line flag. FFmpeg is the prebuilt exception: initialize its pinned
submodule before configuring; the overlay installs the selected x86/x64
binaries and generates x64 MSVC import libraries with `lib.exe`. It does not
compile FFmpeg or run GNU build tools.

```bat
git submodule update --init third_party/windows/ffmpeg
git -C third_party/escargot submodule update --init third_party/walrus
git -C third_party/escargot/third_party/walrus submodule update --init third_party/sljit
```

```bat
git clone https://github.com/microsoft/vcpkg C:\src\vcpkg
C:\src\vcpkg\bootstrap-vcpkg.bat
set VCPKG_ROOT=C:\src\vcpkg
```

For x86, use an x86 Native Tools prompt:

```bat
cmake -S . -B build\windows-x86 -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_PROCESSOR=x86 ^
  -DSTARFISH_WINDOWS_ENABLE_MULTIMEDIA=ON ^
  -DSTARFISH_WINDOWS_BUILD_SHELL=ON ^
  -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" ^
  -DVCPKG_TARGET_TRIPLET=x86-windows
cmake --build build\windows-x86 --target starfish.windows_shell --parallel
```

For x64, use an x64 Native Tools prompt:

```bat
cmake -S . -B build\windows-x64 -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_PROCESSOR=AMD64 ^
  -DSTARFISH_WINDOWS_ENABLE_MULTIMEDIA=ON ^
  -DSTARFISH_WINDOWS_BUILD_SHELL=ON ^
  -DCMAKE_TOOLCHAIN_FILE="%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" ^
  -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build\windows-x64 --target starfish.windows_shell --parallel
```

Building `starfish.windows_shell` also builds `Starfish.dll`. Run
`Release\StarfishShell.exe [URL-or-HTML-file]`; with no argument it opens a
built-in smoke page. The pure Win32 shell uses no .NET, WinForms, or MSBuild,
and no Windows-specific bridge inside the engine: like the other ports it drives
`LWE::WebContainer` through the public `inc/LWEWebView.h` API only. Its UI
thread owns the native window, WGL presentation, input, and IME; the engine runs
on the LWE thread that `LWE::LWE::Initialize` starts inside the DLL
(`InitializeOption::PreferSeparateThread`), and the embedding API marshals every
call there. Set
`STARFISH_WINDOWS_BUILD_SHELL=OFF` (the default) when only the DLL is needed.

Windows builds read the current user's proxy settings on the first HTTP or
HTTPS request that uses them, including automatic configuration (PAC). The
engine uses the first route Windows returns for each URL and stops a redirect
that needs a different route. An explicit proxy set by an embedder takes
precedence. Restart the process to reload the initial proxy settings.

Multimedia is on by default for both x86 and x64. MP4Parser and WebM are emitted
as `mp4parse.dll` and `webm.dll`; set
`STARFISH_WINDOWS_ENABLE_MULTIMEDIA=OFF` for an engine-only build. Escargot,
gc-lib, Clipper, skia_matrix, and libtuv are also separate DLLs. vcpkg uses
dynamic triplets and CMake copies their runtime DLLs and Fontconfig
configuration beside `Starfish.dll`. libtuv (`tuv.dll`) supplies the engine
idler/timer loop and is built from `third_party/libtuv` by this repository's own
CMake target, the same way skia_matrix is. The official
PThreads4W port is built from source with the
active MSVC toolchain and deployed as `pthreadVC3.dll`; the vcpkg path does
not use the checked-in VC2010-era `pthreadVC2.dll`. A target Windows system
must provide the Visual C++ runtime and the Windows system `icu.dll` API.

The x86/x64 LGPL shared FFmpeg prebuilt packages are pinned separately in
`third_party/windows/ffmpeg`, on the external submodule branch
`modules/third_party/windows/ffmpeg`. It retains the five media libraries,
development files, license, source archives, and archive checksums, so its
availability does not depend on upstream nightly release retention.
`USE_FFMPEG_MEDIA_PLAYER=1` and `STARFISH_WINDOWS_ENABLE_MULTIMEDIA=ON` select
`MediaPlayerFFmpeg` by default. The five runtime DLLs are deployed next to
`Starfish.dll`, with license and package provenance in `licenses/ffmpeg`;
Windows audio uses shared-mode WASAPI with interleaved S16 PCM,
while Linux uses PulseAudio. An unavailable audio endpoint leaves decoding and
video playback usable. Web Audio also uses WASAPI and is on by default with
this backend. Set `-DWEBAUDIO=0` to omit it.
Windows also enables WebAssembly by default and deploys the Walrus DLL
beside `Starfish.dll`. Set `-DENABLE_WASM=0` to omit it.
`-DUSE_FFMPEG_MEDIA_PLAYER=0` selects the mock Windows player;
`-DSTARFISH_WINDOWS_ENABLE_MULTIMEDIA=OFF` removes the multimedia surface.
The prebuilt dependency remains part of the vcpkg manifest in both cases.

With the Windows shell enabled, verify the libraries and audio cancellation:

```bat
cmake --build build\windows-x64 --target starfish.windows_ffmpeg_smoke starfish.windows_mp4_fragment_smoke --parallel
build\windows-x64\Release\MP4FragmentSmoke.exe
build\windows-x64\Release\FFmpegSmoke.exe --audio
python tool\windows\test_progressive_media.py --browser build\windows-x64\Release\StarfishShell.exe
python tool\windows\test_media_rendering.py --browser build\windows-x64\Release\StarfishShell.exe
```

Use `build\windows-x86` for the x86 build. The library probe tests PCM decoding,
resampling and RGBA conversion; `--audio` also checks cancellation and reset
with the default endpoint, reporting explicitly when no endpoint exists.
The browser regression checks audio-only WAV, software H.264/AAC video,
playback timing, pause, paused seek and ended. It uses local fixtures and a
local HTTP server, and also runs on Linux under the usual `xvfb-run` wrapper
with `STARFISH_MEDIA_PLAYBACK_TEST=ON` for frame inspection.
The rendering regression checks progressive H.264 and MSE H.264/AV1, including
actual Windows framebuffer colors. Screenshot mode uses an offscreen ANGLE
buffer, so these checks also run from SSH or CI without an interactive desktop.

The shell accepts `--disable-web-security` as an explicit test opt-out;
normal invocations keep web security enabled. Windows multimedia defaults
on (`STARFISH_WINDOWS_ENABLE_MULTIMEDIA=ON`).

To check a YouTube iframe with sound in an interactive Windows desktop:

```bat
python tool\windows\run_youtube_iframe.py --browser build\windows-x64\Release\StarfishShell.exe
```

Use `--video VIDEO_ID` to select another video. The helper serves the iframe
over local HTTP and bypasses the corporate proxy only for loopback addresses;
YouTube requests continue to use the proxy from `HTTP_PROXY`/`HTTPS_PROXY`.
Test builds (`STARFISH_MEDIA_PLAYBACK_TEST=ON`, or outside Windows a
`CMAKE_BUILD_TYPE=Debug` or `ENABLE_TEST=1` build) allow the network libraries
to read proxy environment variables directly. The Release MiniBrowser and
tabbed browser can set a proxy explicitly using the shell options above.
For direct media requests, FFmpeg accepts only an `http://` proxy URL and
still honors `no_proxy`. The helper's status reports
playing time, mute and volume. Diagnostic logs use the existing compile-time
logging configuration; no environment switch enables FFmpeg tracing.

For repeated builds, enable a vcpkg binary cache, for example:

```bat
set "VCPKG_BINARY_SOURCES=clear;files,C:\vcpkg-cache,readwrite"
```

## How to Compile: Android
### Prerequisite
```
export ANDROID_HOME=$HOME/Your/Android/Sdk
```
android-ndk-r16b

### Compile LWE
```
cd build/android/apk
gradle build
```

## Testing

For the upstream agent-browser native E2E suite, see the
[agent-browser E2E tests](tool/automation/agent-browser-e2e/README.md).

### Prerequisite
```sh
# install imgdiff tool
ninja install_pixel_test_dep
```

Starfish's own tests are in `tests/`, by how a test is judged:
`tests/assertion/` holds pages that judge themselves, `tests/crash/` pages that
only have to survive, `tests/fixtures/` what they share, and `tests/cdp/` and
`tests/cli/` the CDP and CLI suites; a test named `hidpi-*` runs at device
pixel ratio 2. Image-compared tests are in `tests/pixel/`,
a submodule because of their size (`git submodule update --init tests/pixel`).
Upstream test suites are in `third_party/`; Chromium's CDP tests are in the
sparse `third_party/blink` checkout (`./tool/blink/fetch.sh`). Reftests are the
WPT reftests, run straight out of the `third_party/wpt` submodule (see
`docs/wpt.md`), and the WebKit, Blink and Gecko reftests. The WebKit
LayoutTests (`webkit_test`), Blink web tests (`blink_test`) and Gecko tests
(`gecko_test`) run out of `third_party/webkit`, `third_party/blink` and
`third_party/gecko`, sparse checkouts that `./tool/<vendor>/fetch.sh` makes
(see `docs/webkit_layouttests.md`, `docs/blink_web_tests.md` and
`docs/gecko_tests.md`).

Run display-independent tests directly. For example, CDP tests with a
`glib_headless` backend and shell do not need Xvfb. Check the runner and its
subprocesses as well as the browser flags: `--headless` alone does not imply
that the entire run is display-independent.

For tests that use X11, EGL on X11, or a virtual screen for pixel comparisons,
use `xvfb-run -s '-screen 0 1920x1080x24' -a`, even on a machine with a live
desktop session. The suites can launch Starfish instances 8-way in parallel,
and a fixed virtual screen keeps pixel and reftest comparisons reproducible.

The unit tests cover the public embedding API (`Starfish unit-test`), and
the tests of the shell itself run apart from them (`Starfish shell-test`).
Both need `-noreset` when using X11/EGL:

``` sh
xvfb-run -s '-screen 0 1920x1080x24 -noreset' -a ./Starfish unit-test
xvfb-run -s '-screen 0 1920x1080x24 -noreset' -a ./Starfish shell-test
```

Xvfb resets itself when its last client disconnects, and Mesa opens and
closes several X connections while it initializes EGL. The unit tests
render offscreen and hold no X connection of their own, so a reconnect can
land in that reset and fail `eglInitialize`.

Regression mode (`--regression-test`) substitutes SamsungOne for every font
family whose name does not contain `Ahem` or `CanvasTest` and loads images
synchronously (`ComputedStyle::loadFont`); the internal and pixel test
drivers pass it by default. `--hide-window` only hides the window, so the
WPT suites, which never pass `--regression-test`, render with the page's
own web fonts and the system fonts, pinned to the CI image's set (DejaVu,
Liberation, Ahem, SamsungOne) through `tool/wpt/fonts.conf`; see
`docs/wpt.md`.

### Summary
``` sh
# Run all test at once
xvfb-run -s '-screen 0 1920x1080x24' -a ./tool/runner/test_runner.py
```
``` sh
# Sub tests
# A. Reftest (WPT reftests from third_party/wpt; see docs/wpt.md)
./tool/runner/test_runner.py wpt_serve_reftest

# B. Khronos WebGL conformance (needs a -DWEBGL=1 build; see docs/khronos_webgl.md)
./tool/runner/test_runner.py khronos_test or vendor_test_[khronos|khronos2|khronossdk]

# C. Internal Test
./tool/runner/test_runner.py internal_test

# Impl unload/reload regression (Debug or -DENABLE_TEST=1 build).
# The executable links neither engine layer: it resolves the impl directly.
# Covers thread reuse at Finalize, explicit shutdown/join, actual unmapping,
# reset of mutable globals/statics, DOM/JS after reload, and worker teardown.
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/impl_unload_test.py \
  --impl out/debug/lib/liblightweight-web-engine-impl.so
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/impl_unload_test.py \
  --impl out/debug/lib/liblightweight-web-engine-impl.so --incremental

# Wait for running JS in a worker and its nested worker before unloading.
# Each script runs beyond the former 1-second forced-cancellation deadline.
# Also unloads while an AudioContext's output thread is still connecting to
# a stand-in PulseAudio socket (skipped with a warning without libpulse).
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/impl_unload_test.py \
  --impl out/debug/lib/liblightweight-web-engine-impl.so \
  --wait-for-worker --cycles 1

# GLib: the same host thread survives every unload/reload with fresh TLS.
# Add --incremental to cover terminal cleanup of the incremental collector.
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/impl_unload_test.py \
  --impl out/debug/lib/liblightweight-web-engine-impl.so --host-thread

# Public API Finalize -> impl unload; then unload/reload the API SO itself.
# Also verifies API state reset and impl restarts while the API stays loaded.
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/impl_unload_test.py \
  --impl out/debug/lib/liblightweight-web-engine-impl.so \
  --api out/debug/lib/liblightweight-web-engine.so
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/impl_unload_test.py \
  --impl out/debug/lib/liblightweight-web-engine-impl.so \
  --api out/debug/lib/liblightweight-web-engine.so --incremental

# GLib: also exercise public Finalize and API unload on a surviving host.
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/impl_unload_test.py \
  --impl out/debug/lib/liblightweight-web-engine-impl.so \
  --api out/debug/lib/liblightweight-web-engine.so --host-thread

# The direct internal test driver accepts STARFISH_BIN to choose a build
# without changing the repository's ./Starfish symlink.
STARFISH_BIN="$PWD/out/release/bin/Starfish" xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/drivers/run_test.py basic tool/reftest/cairo/internal.res common -p8

# WPT allows 60 s per Starfish process by default. See docs/wpt.md.

# Web Audio (x86_64 builds enable STARFISH_ENABLE_WEBAUDIO by default, except
# the Tizen x86_64 emulator, whose buildroot has no FFmpeg).
# CI (.github/workflows/x64_test.yml, x64_test_clang.yml) runs:
#  - webaudio_*.res WPT lists, inside wpt_serve_testharness (2 jobs in the
#    same wpt serve session as the other lists);
#  - tool/webaudio/test_media_output.py (skips without pulseaudio/parec);
#  - tool/webaudio/test_api_probes.py (API checks no runnable WPT covers:
#    SharedArrayBuffer views, MediaElementAudioSourceNode constructor,
#    sub-sample and exact-time scheduling, ScriptProcessorNode setup and
#    latency, renderSizeHint quanta, constructor checks in a detached
#    document, AudioWorklet module loading and registerProcessor(), and
#    node creation and channel changes running out of memory under an
#    address-space limit (RLIMIT_AS) set relative to what the browser
#    uses once the page is set up; no audio device needed; the
#    AudioWorklet group needs -DAUDIO_WORKLET=1, which CI builds with);
#  - tool/webaudio/test_graph_thread.py in the clang build job (skipped with
#    a warning when Clang's TSan runtime is missing).
# Everything needing FFmpeg (compressed decoding, MSE, decoder Valgrind)
# is manual, although CI builds with USE_FFMPEG_MEDIA_PLAYER=1.
xvfb-run -s '-screen 0 1920x1080x24' -a ./tool/runner/test_runner.py wpt_serve_testharness_webaudio

# The FFmpeg-only checks below use a second build directory:
cmake -Bout/ffmpeg -DCMAKE_BUILD_TYPE=Release -DBACKEND=glib_cairo_gl -DSHELL=x11 \
  -DTARGETNAME=Starfish -DUSE_FFMPEG_MEDIA_PLAYER=1 -G Ninja
ninja -C out/ffmpeg starfish.executable

# On Linux, AudioContext uses libpulse-simple.so.0 at runtime when available;
# otherwise it renders silently. No PulseAudio development package is needed.
# Each real-time AudioContext or playing <audio> element opens its own
# PulseAudio client; at most 8 are open at once (further ones render
# silently against the wall clock).
# OfflineAudioContext returns rendered PCM without an output device.

# Web Audio API probes (CI): runs tool/webaudio/api_probes.html groups over a
# loopback HTTP server and checks their PASS/FAIL lines.
STARFISH_BIN="$PWD/out/release/bin/Starfish" xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_api_probes.py

# Linux media PCM regression (CI): needs pulseaudio, pactl, and parec.
# Starts an isolated null sink; no sound is sent to physical speakers.
# Checks loop playback rates and real PCM/automation while JavaScript blocks.
# Also repeats context creation, graph mutation, suspend/resume, and close.
STARFISH_BIN="$PWD/out/release/bin/Starfish" xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_media_output.py

# Linux MSE -> Web Audio PCM regression (manual): requires the FFmpeg build
# above and the ffmpeg CLI (generates an AAC fixture). No audio device is needed.
STARFISH_BIN="$PWD/out/ffmpeg/bin/Starfish" xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_mse_source.py

# Valid compressed WAVE fallback (manual): requires the FFmpeg build and
# ffmpeg CLI.
STARFISH_BIN="$PWD/out/ffmpeg/bin/Starfish" xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_compressed_wave.py

# Native decoder cleanup and local-file rejection (manual): requires the
# FFmpeg build directory above, FFmpeg development libraries/CLI, Valgrind
# and a C++ compiler. Compiles only decoder sources into a temporary directory.
xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_decoder_memory.py --build-dir out/ffmpeg

# Native audio demuxing versus reference PCM (manual): requires the
# FFmpeg build directory, development libraries/CLI, libvorbis-dev (test-only
# Xiph Vorbis reference decoder), and a C++ compiler.
# Tests MP3, FLAC, ADTS, Ogg, WebM/Matroska, MP4/fMP4, MOV and WAVE,
# including gapless trimming, metadata, Ogg multiplexing/chaining, MP4 edits,
# ALAC, high-resolution PCM and malformed/truncated input. Vorbis is compared
# with Xiph's decoder because FFmpeg can mis-trim sub-frame Ogg clips.
# Matroska Opus comparisons decode untrimmed packets, then apply CodecDelay
# and independently demuxed discard padding to the reference PCM.
# The decoder test executable does not link libavformat. Add --sanitize
# to run with Address/Undefined sanitizers.
xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_native_audio.py --build-dir out/ffmpeg

# Test the Tizen PCM converter on the host. This mode compares decoder PCM
# at its original rate and tests passband accuracy, anti-aliasing, resampling
# length and filtering across block boundaries.
xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_native_audio.py --build-dir out/ffmpeg --native-pcm

# Scan the pinned WPT audio/video corpus as well (audio tracks, up to 30 s
# and the AudioBuffer limit). Writes a per-file JSON report under /tmp.
xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_native_audio.py --build-dir out/ffmpeg \
    --corpus-only --corpus third_party/wpt --report /tmp/native-audio-corpus.json

# Native graph/connection-queue ThreadSanitizer stress test (CI, clang job):
# requires Clang 18 with its TSan runtime and an existing configured Ninja
# build. Compiles into a temporary directory; does not replace the browser
# build's objects. Covers AudioGraph, AudioBus and AudioParamTimeline with a
# silent device, not DOM/GC, PulseAudio or all DSP handlers. Override
# --compiler if needed.
xvfb-run -s '-screen 0 1920x1080x24' -a \
  python3 tool/webaudio/test_graph_thread.py --build-dir out/release

# D. CDP Test
# Behavior tests require the pinned private Blink HTTP service, including
# its trusted image and network isolation (tool/cdp_test/README.md).
./tool/cdp_test/run.py all --worker

# E. LWE CLI Test
python3 tool/cli_test/run_cli_test.py

# F. WebKit LayoutTests (run ./tool/webkit/fetch.sh first; see docs/webkit_layouttests.md)
./tool/runner/test_runner.py webkit_test

# G. Blink web tests and Gecko tests (run ./tool/blink/fetch.sh and
#    ./tool/gecko/fetch.sh first; see docs/blink_web_tests.md, docs/gecko_tests.md)
./tool/runner/test_runner.py blink_test
./tool/runner/test_runner.py gecko_test
```

### Scripted browser automation E2E

Run the same local scenarios in Chrome, LWE, and Lightpanda through
`agent-browser` and CDP. No agent or model is required. Install Python 3,
Chrome, Lightpanda, and `agent-browser` (verified with 0.31.1).
Build LWE with CDP enabled and the `glib_headless` backend and shell. This
setup runs without Xvfb; a build that uses X11 still needs a display.

```bash
bash tool/automation/scripted-browser-e2e/run-browser-e2e.sh \
  --lwe-bin out/headless/bin/lightweight-web-engine \
  --report /tmp/starfish-automation.json
```

The default runs each scenario once in each browser. Use `--count N` for
repeated measurements, with a fresh browser per sample and a rotating browser
order. The default LWE path is `out/headless/bin/lightweight-web-engine`
relative to the current directory. Use `--target both` to run Chrome and LWE
without Lightpanda, or `--target lightpanda` to run only Lightpanda.

Each module under `tests/automation/scenarios/` declares its entry page
relative to `tests/automation/fixtures/` and runs the scenario through the
same browser driver. Use `--scenario form-submit` to select one scenario,
or omit `--scenario` to run them all. Scenario failures appear in the report
but do not make the runner exit nonzero. Setup or runner errors do. The table
shows the pass count and median scenario time in
milliseconds. With at least five passing samples, it also shows Tukey whiskers
(the smallest and largest samples within 1.5 IQR of the quartiles) and the
number of outliers. Q1 and Q3 use linear interpolation. Timing statistics use
passing runs only, and the pass count shows failures. The JSON report includes
Q1, Q3, and IQR as well as the displayed statistics. It also includes the
raw samples, browser setup and CDP attach times, and individual command times.

Scenario time includes client overhead and page waits, but excludes browser
startup and cleanup. It is not an engine-only benchmark.

### Browser memory comparison

For background on browser comparison methods, see
[mh-byun/starfish#21](https://github.sec.samsung.net/mh-byun/starfish/issues/21).
Its measurements are reference material, not a baseline for this runner.

On Linux, build the headless executable for memory comparisons:

```bash
cmake -S . -B out/headless -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBACKEND=glib_headless -DSHELL=glib_headless -DSTARFISH_ENABLE_CDP=1
ninja -C out/headless starfish.executable
```

This uses the default approximate headless layout. It is not equivalent to a
build with `HEADLESS_ACCURATE_LAYOUT=1`. Measure PSS separately from timing:

```bash
python3 tool/automation/measure-memory/memory.py --url https://example.com/ \
  --report /tmp/starfish-memory.json
```

Edit the named external URLs in `tool/automation/measure-memory/memory.json`,
or pass `--url` to measure one URL instead. Each browser opens each URL in a fresh
process. The runner waits until `document.readyState` is `complete` through
CDP, waits another two seconds, and takes one PSS sample. It repeats this in
five fresh processes per browser. Use `--count`, `--samples`, `--interval`,
`--settle`, and `--load-timeout` to change the procedure. Load time includes
client overhead and ends at the ready-state check. A complete document does
not guarantee that dynamic content has loaded or that an error page was not
served. Progress shows one result per run. The summary reports median,
minimum, maximum, Q1–Q3, and outlier count for the distribution of per-run
medians. Outliers use the 1.5 IQR rule. Q1–Q3 and outliers require at least
five runs. The JSON report records each sample in KiB. PSS is summed
over the browser process tree, excluding `agent-browser`. Dynamic pages and
changing external sites may prevent a fair comparison.

The x64 PR workflow reviews the configured live sites using Chrome
and the PR build of Starfish. Chrome sends the observed Starfish user agent.
Both browsers connect directly, independently of the runner's proxy settings.
Edit `tool/ci/site_review_sites.json` to configure unique site names (letters,
digits, hyphens or underscores), URLs and elapsed capture times in seconds.
One runner captures up to three sites at once. Each site uses its own Xvfb
display and Starfish storage directory.
Multiple timestamps show how the page changes over time.
Both browsers select the corporate notice’s one-time-use control when it
appears and start the capture timer after navigation completes.
Sites can optionally specify inputs on the same timeline as their screenshots.
For example, these actions press Enter, click a button with the exact visible
label “Play”, click a CSS selector, and click the center of the viewport:

```json
{
  "name": "Game",
  "url": "https://example.org/game",
  "actions": [
    {"at": 3, "key": "Enter"},
    {"at": 5, "button": "Play"},
    {"at": 8, "selector": "#controls .start"},
    {"at": 12, "point": [0.5, 0.5]}
  ],
  "capture_seconds": [10, 20]
}
```

Times are seconds after navigation. At the same timestamp, actions run in list
order before the screenshot. Points are viewport fractions from the top left.
Each browser finds button or selector targets in its own top-level document;
the runner waits up to ten seconds for both targets to be clickable.
Supported keys are Enter, Escape, Space, Tab, Backspace, the four Arrow keys,
and single ASCII letters and digits. On an action failure the runner reports
the step, skips remaining inputs, and still takes the scheduled screenshots.

The ReCAPTCHADemo entry captures Starfish before and after clicking the
checkbox on Google's official demo. The test passes when the checkbox is
accepted or the challenge opens. The CI log includes the click coordinates
and outcome, and the report links to the Starfish screenshots.

The YouTubeEmbed entry serves the existing YouTube playback test page on
loopback and captures the embedded video in Chrome and Starfish.

All Linux capture runners use the SHA-256-pinned Ubuntu 24.04 amd64 runtime
bundle in BART under `starfish-site-review/`. It contains Chrome
158.0.8127.88-1, Playwright 1.55.0, Pillow 11.3.0 and their Python 3.12 wheels.
pip installs entirely from the local wheels. Browser screenshots are published
on a per-PR image branch in this repository. The PR comment shows a table for
each site with one column per captured browser and one row per capture time.
The rendering review runs for every PR, including PRs from forks. CI uses
BART caches or Actions artifacts to transfer build outputs and captures
between jobs. BART caches are scoped to each run and removed when the PR
closes. A new run cancels the previous run for the same PR.

If you want to capture the screenshot on the command line, use:

``` sh
# Starfish
ELM_ENGINE="shot:file=[capture.png]" ./run.sh [filepath=*.html] --pixel-test --width=800 --height=600
```

### Product security regressions

Build with `-DCMAKE_BUILD_TYPE=Release` (or `RelWithDebInfo`),
`-DENABLE_TEST=0`, and the product's WebGL setting. Then run:

```sh
xvfb-run -s '-screen 0 1920x1080x24' -a python3 tool/runner/product_security_test.py \
  --browser <build>/bin/lightweight-web-engine --feature webgl=on
```

Use `--feature webgl=off` for a product without WebGL. With no selection,
all registered security groups run. List cases with `--list`, or select groups
and glob patterns with repeated `--group` and `--case` options, for example
`--group file-origin --case '*xhr*'`.

Cases live in `tool/runner/security_cases/`; adding a group needs no runner
or CI workflow edits. Groups own their fixture routes, feature settings,
timeouts and optional output validators. See that directory's
[extension guide](tool/runner/security_cases/README.md) for the case contract.
The runner requires native test bindings to be absent. Registered cases that
support native assertions also run through the existing `internal_test`
driver. The external runner remains for product-build validation.

### Khronos WebGL Conformance Tests

The [Khronos WebGL conformance suites](https://github.com/KhronosGroup/WebGL)
(1.0.3, 2.0.0 and the development `sdk/tests`) are pinned as the
`third_party/webgl` submodule and served unmodified; `./tool/runner/test_runner.py
khronos_test` runs the curated lists in `tool/reftest/cairo/khronos_webgl*.res`
against a `-DWEBGL=1` build. GCC CI builds once with
`-DCMAKE_BUILD_TYPE=Release -DENABLE_WASM=1 -DWALRUS_JIT=ON` on the company
runner and publishes the shell, CLI and libraries. Two WebGL jobs reuse
`out/webgl-ci/bin/lightweight-web-engine`: `khronos_deqp_test` runs on a
self-hosted Linux runner with `nproc` parallel tests and `LP_NUM_THREADS=1`,
forcing software Mesa llvmpipe; `khronos_conformance_test` runs the remaining
tests on the company runner with 8 parallel tests and `LP_NUM_THREADS=4`.
The split preserves all active tests and known-failure comments. Run either
suite locally under `xvfb-run`; use `--khronos-jobs "$(nproc)"` for dEQP
parallelism. Khronos runs print completed/pass/fail counts and elapsed time
every 30 seconds, including when all remaining tests are still running.
Clang CI builds Starfish and runs `khronos_smoke_test` in the same job.
The 20-test subset covers WebGL 1, WebGL 2 and the SDK. Run it locally with
`./tool/runner/test_runner.py khronos_smoke_test` under the same `xvfb-run`
wrapper. Clang keeps 8 parallel tests with `LP_NUM_THREADS=4`.
See `docs/khronos_webgl.md` for how results are collected and how to move
the pin.

### WebKit LayoutTests

The [WebKit LayoutTests](https://github.com/WebKit/WebKit/tree/main/LayoutTests)
of `dom/html` and the `fast/*` directories named in `./tool/webkit/fetch.sh`
are pinned as the `third_party/webkit` submodule and served unmodified. The
WebKit tree is several GB, so `git submodule update` skips it;
`./tool/webkit/fetch.sh` checks out only those directories.
`./tool/runner/test_runner.py webkit_test` runs the list in
`tool/reftest/cairo/webkit.res`: text tests, and reftests, which need
`tool/imgdiff/imgdiff` like `wpt_serve_reftest`. See
`docs/webkit_layouttests.md` for how results are collected and how to move
the pin.

### Blink web tests and Gecko tests

Chromium's [Blink web tests](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/web_tests/)
and Firefox's DOM mochitests and layout reftests are pinned the same way, as
the `third_party/blink` and `third_party/gecko` submodules, and served
unmodified out of sparse checkouts that `./tool/blink/fetch.sh` and
`./tool/gecko/fetch.sh` make. `./tool/runner/test_runner.py blink_test` and
`gecko_test` run the lists in `tool/reftest/cairo/blink.res` and `gecko.res`;
both lists also hold reftests, as WebKit's does. See `docs/blink_web_tests.md` and `docs/gecko_tests.md`.

### Web Platform Tests

We use the [Web Platform Tests](https://github.com/w3c/web-platform-tests). The Web Platform Tests Project is a W3C-coordinated attempt to build a cross-browser testsuite for the Web-platform stack.

They are pinned as the `third_party/wpt` submodule and served unmodified by
`wpt serve` (see `docs/wpt.md`).

To run the Web Platform Tests, use:

``` sh
./tool/runner/test_runner.py wpt_serve_[name]
```

For an uncurated status report covering all browser URLs in the supported test
types, see the [WPT status board workflow](docs/wpt.md#status-board).

### JS Debugging
If you enable debugger feature when build,
You can debug JS with escargot vscode extension.
See: [escargot-vscode-extension](https://github.com/Samsung/escargot-vscode-extension)

## Misc.
