# Building Laetoli

Laetoli needs CMake 3.21, a C++17 compiler, Ninja and SDL2 2.0.20 or later. It has no other dependency: what else it uses is
in `third_party/` or written here.

## macOS

With [Homebrew](https://brew.sh):

```sh
brew install cmake ninja sdl2
cmake --preset release && cmake --build --preset release
build/release/laetoli --game-dir <your game>
```

## Linux

On Debian or Ubuntu:

```sh
sudo apt install cmake ninja-build g++ libsdl2-dev
cmake --preset release && cmake --build --preset release
build/release/laetoli --game-dir <your game>
```

Other distributions name the same packages their own way.

## Windows

From a Visual Studio 2022 x64 developer prompt, with SDL2's
[VC package](https://github.com/libsdl-org/SDL/releases) unpacked beside the source:

```bat
cmake --preset release -DCMAKE_PREFIX_PATH=%CD%\SDL2-2.32.10\cmake
cmake --build --preset release
build\release\laetoli.exe --game-dir <your game>
```

The tests' scripts need a POSIX shell: Git for Windows' `sh`.

## Tests

```sh
cmake --build --preset release --target all tests
LAETOLI_GAME_DATA=<your game> ctest --preset release
```

Without `LAETOLI_GAME_DATA` the tests that need the game's files skip, and the rest run. With it, the level tests play every
level from its start and hold each page to the original's.

The other presets: `asan` (AddressSanitizer and UndefinedBehaviorSanitizer), `gcc`, `fuzz` (libFuzzer on the file readers,
with clang) and `coverage`.

## The downloads

Each release's files are made by a script in `packaging/`, which `.github/workflows/release.yml` runs on a tag:

| Download | Script | Where it runs |
|---|---|---|
| `laetoli-<version>-macos-universal.dmg` | `sh packaging/make_dmg_macos.sh` | a Mac; it builds a static SDL2 for both architectures first |
| `laetoli-<version>-x86_64.AppImage` | `bash packaging/build_appimage_linux.sh [--release]` | Ubuntu 22.04, as the oldest system it's for |
| `laetoli-<version>-windows-x86_64.zip` | `sh packaging/package_windows.sh` | after the Windows build above, in Git's `sh` |

## The gate

`scripts/gate_local.sh` is the check every change passes: the content, layer, size, complexity and frame-loop checks,
clang-tidy, the build and every test. Where the compiler is clang, as on a Mac, it also builds and tests with the newest
`g++-N` on the PATH (`brew install gcc`), as CI's Linux build does.

## Handhelds

`packaging/build_handheld_release.sh --src <tree> --out <folder>` makes `laetoli-<version>-portmaster.zip`: it builds the
64-bit and 32-bit ARM binaries with [zig](https://ziglang.org) (`cmake/toolchains/`), strips and checks them, and packs them
with `packaging/build_port_portmaster.sh`. Besides zig it needs Homebrew's `llvm` for its tools, and SDL2 built for each target
in a sysroot, `$LAETOLI_CROSS/sysroot` and `sysroot-armhf`: only its headers and a library to link against, as the device's
own SDL2 is what runs. `--check <PortMaster-New checkout>` also runs PortMaster's own check on the package.
