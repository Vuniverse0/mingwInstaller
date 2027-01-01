# MinGW-W64 Installer

Online installer with a GUI for the [MinGW-W64 builds by niXman](https://github.com/niXman/mingw-builds-binaries/releases).
One [`.exe`](https://github.com/Vuniverse0/mingwInstaller/releases), nothing else to download or install.

- Installs any build from the release list: every GCC version, revision, architecture, thread model
  (posix, win32, mcf), exception model and C runtime. New kinds of builds appear in the list by themselves.
- Resumes a broken download and checks the SHA-256 published by GitHub and the CRC of every file.
- Replaces an existing installation only after the new one has been unpacked successfully.
- `mingwInstaller.exe` is for 64-bit Windows, `mingwInstaller-32bit.exe` also runs on 32-bit Windows.
- Doesn't need administrator rights unless the chosen folder does.

## Building

**With a script.** Double-click `build-release.bat` or `build-debug.bat`. The result is `dist\mingwInstaller.exe` or
`dist\mingwInstaller-debug.exe`. The scripts use the compiler, CMake and Ninja that come with CLion, or those in `PATH`.
To use another compiler: `set MINGW_DIR=C:\path\to\mingw64` before running the script.

**In CLion.** Open the folder: the `Debug` profile works at once. For the release build, open
Settings | Build, Execution, Deployment | CMake, select the `Release` profile and tick *Enable profile* (CLion keeps
profiles from `CMakePresets.json` disabled until then). Choose the `mingwInstaller` target, then build, run or debug.

**By hand.** CMake 3.20+, Ninja and MinGW-W64 (GCC 13 or newer, tested with 13 and 16):

```
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
```

Each way gives a single file that needs only DLLs that are part of Windows. The libraries are part of the
project and are built with it, so there is nothing to install or download. The first build takes a few minutes, because it
builds FLTK too. To cross-compile on Linux, add
`-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake` or `cmake/mingw-w64-i686.cmake`.

The debug build has symbols and opens a console with a log.

| Part | Where it comes from |
| --- | --- |
| [FLTK](https://www.fltk.org/) 1.4.5 | source in `third_party/fltk-1.4.5.tar.xz`, without tests, examples, documentation and tools |
| [LZMA SDK](https://www.7-zip.org/sdk.html) 22.01 | source in `third_party/lzma2201`, only the files that are used |
| HTTPS | WinHTTP, part of Windows |

## Releasing

Change the version in `CMakeLists.txt`, commit, and push a tag with the same number, for example `2.0.0`.
GitHub Actions builds both files, checks that they are static and attaches them to the release.

## Source layout

- `src/core`: release list, archive reader, errors. No Windows or GUI code, also builds on Linux
- `src/platform`: networking, folders, shortcuts
- `src/app`: the installation itself, on a worker thread
- `src/ui`: the window
- `tests`: configure with `-DINSTALLER_TESTS=ON`

## License

Apache License 2.0
