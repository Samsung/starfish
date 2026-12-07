# Windows gperf 3.0.1

The vendored executable is byte-identical to `bin/gperf.exe` in the
[GnuWin32 3.0.1 binary release](https://downloads.sourceforge.net/project/gnuwin32/gperf/3.0.1/gperf-3.0.1-bin.zip).
The release README identifies [gperf-3.0.1-src.zip](gperf-3.0.1-src.zip)
as its source package. This is an unmodified copy of the
[GnuWin32 source release](https://downloads.sourceforge.net/project/gnuwin32/gperf/3.0.1/gperf-3.0.1-src.zip).

## Build from the archived configuration

Use a Windows POSIX shell with GNU make, 32-bit MinGW GCC and G++,
and MinGW binutils (including windres) on PATH. From this directory:

```sh
unzip gperf-3.0.1-src.zip
cd src/gperf/3.0.1/gperf-3.0.1
make -C lib all
make -C src all
./src/gperf.exe --version
```

Keep the extracted directories together. The archived Makefiles use
relative paths to the adjacent, already patched `gperf-3.0.1-src` tree.
The build directory includes the Windows resource files, configured
Makefiles, original configure invocation in `config.log`, and packaging
changes in `gperf-3.0.1-src.diff`. The recorded flags target the historical
32-bit toolchain. Rebuilding with a current compiler may require changes.
Normal Starfish builds install the prebuilt executable.
