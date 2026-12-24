# Building

This is the one build guide for **libgui**, **Snes9x GX**, **FCE Ultra GX**
and **Visual Boy Advance GX**. All four build for GameCube, Wii, Wii U, Switch, and
Linux (SteamOS and desktop) from a single source tree. The console builds share the
devkitPro toolchain and its dependencies; the Linux build uses your system's
compiler and libraries instead. The project READMEs only add what is specific to
that project (extra libraries, output file names) and link here.

**Building only for Linux?** Skip straight to
[Linux (SteamOS and desktop)](#linux-steamos-and-desktop), then
[Build the project](#3-build-the-project). You need neither devkitPro nor the
libraries in section 2.

The GitHub Actions workflow in each repository (`.github/workflows/build.yml`)
is a complete, working reference for every step below. If this page and the
workflow ever disagree, the workflow is right. Please open an issue or a pull
request so the page can be corrected.

You do not need to be a developer to follow this guide, but you should be
comfortable with a command line.

## 1. Install the toolchain

Install [devkitPro](https://devkitpro.org/wiki/Getting_Started). On Windows
use the installer and the MSYS2 shell it provides (the package manager is
`pacman`). On Linux and macOS install `dkp-pacman` (the package manager is
`dkp-pacman`). The commands below are written with `dkp-pacman`; use `pacman`
if you are on Windows. Prefix them with `sudo` where your setup needs it.

Update the package database first:

```sh
dkp-pacman -Syu
```

Make sure the devkitPro environment variables are set (the installer does this
for you; on Linux/macOS add them to your shell profile):

```sh
export DEVKITPRO=/opt/devkitpro
export DEVKITPPC=$DEVKITPRO/devkitPPC
```

### GameCube, Wii and Wii U: devkitPPC

Install `devkitPPC` and the PowerPC portlibs (not needed if you only build for
Switch, which uses devkitA64, below):

```sh
dkp-pacman -S devkitPPC ppc-pkg-config ppc-freetype ppc-libpng ppc-zlib \
              ppc-libvorbisidec ppc-libogg
```

The three emulators also need `ppc-mxml` on these consoles (libgui itself does not):

```sh
dkp-pacman -S ppc-mxml
```

For every console you also need **CMake** and **Ninja**, which are used to build `libsmb2`
(section 2). If `ninja` is not on your `PATH`, install it with your system
package manager (for example `apt install ninja-build`).

The language files (`data/lang/*.lang`) are compiled to message catalogs by the build, so every platform also needs **msgfmt**
from GNU gettext (for example `apt install gettext`; on devkitPro's MSYS2 `pacman -S gettext`). The build stops with a
message if it is missing.

### GameCube and Wii

Install `libogc2`, which provides the FAT, ISO9660, DVD, network and
controller libraries the Makefiles link against. libgui builds against
`libogc2`, not the original `libogc`. First add the libogc2 package repository
by following the instructions at
<https://github.com/extremscorner/pacman-packages#readme>, then:

```sh
dkp-pacman -S libogc2
```

When asked for a `libogc2-libfat` provider, `libogc2-libdvm` is generally
preferred (see the [libogc2 README](https://github.com/extremscorner/libogc2#installing)).

### Wii U

Install the Wii U toolchain, which provides `wut` (and with it `libwhb`):

```sh
dkp-pacman -S wiiu-dev
```

### Switch

Install the Switch toolchain, which provides libnx, deko3d and `uam` (the shader compiler the build runs on
`source/drivers/nx/shaders`), plus the Switch portlibs. GNU gettext (`msgfmt`) is needed for the language files, as on
every platform:

```sh
dkp-pacman -S switch-dev switch-portlibs
export DEVKITA64=$DEVKITPRO/devkitA64
```

The emulators also need `mxml`. devkitPro only packages it for PowerPC (`ppc-mxml`), so each emulator
repository carries a script that builds the static library from source and installs it into the Switch portlibs
(libgui itself does not need it). Run it once from the emulator's root directory:

```sh
bash .github/scripts/build-mxml-switch.sh
```

### Linux (SteamOS and desktop)

The Linux build needs no devkitPro and none of the libraries in section 2: only a host C++ compiler, make, `pkg-config`,
`glslangValidator` (which compiles the shaders in `source/drivers/sdl/shaders` to SPIR-V), `msgfmt`, and the development
files of SDL3 (**3.2 or newer**, for SDL_GPU), FreeType, libpng, zlib and Tremor (`libvorbisidec`) with libogg. Running
the result needs a GPU with Vulkan. On Ubuntu and Debian:

```sh
sudo apt install build-essential pkg-config glslang-tools gettext libfreetype-dev libpng-dev zlib1g-dev \
                 libvorbisidec-dev libogg-dev
```

The three emulators also need `mxml`:

```sh
sudo apt install libmxml-dev
```

SDL3 is in the package repositories of recent distributions:

```sh
sudo apt install libsdl3-dev
```

Where it is not (Ubuntu 24.04, for example), build it from source. SDL needs CMake, Ninja and the development files of
the display and audio systems it is going to support:

```sh
sudo apt install cmake ninja-build git libasound2-dev libpulse-dev libdrm-dev libgbm-dev libudev-dev libvulkan-dev \
                 libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxtst-dev \
                 libxkbcommon-dev libwayland-dev libdecor-0-dev

git clone --depth 1 --branch release-3.4.22 https://github.com/libsdl-org/SDL.git
cmake -S SDL -B SDL/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
cmake --build SDL/build
sudo cmake --install SDL/build
sudo ldconfig
```

SteamOS keeps its system partition read-only, so build on a desktop distribution or in a container and copy the result
over. The emulators' released builds are made in the
[Steam Linux Runtime 4.0 SDK](https://gitlab.steamos.cloud/steamrt/steamrt4/sdk) container
(`registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk`), which has SDL3 packaged; use it to match them.

Network shares are not built into the Linux build: mount the share with your desktop or `/etc/fstab` and it is an
ordinary folder.

Run the libgui demo with `./libgui-linux-demo`. It starts borderless fullscreen; set `LIBGUI_WINDOWED=1` for a 1280x720
window, and press F11 to switch between the two. The keyboard keys are: arrows (D-pad), Return or Space (A), Escape or
Backspace (B), X, Y, Q and E (L and R), Z and C (ZL and ZR), Tab (+), Shift (-) and F1 (Home). The mouse points, left
click is A and right click is B. To run it from Game Mode on a SteamOS device, add it to Steam as a non-Steam game.

## 2. Build the libraries that come from source

`libsmb2`, `libmocha` and `libdvm` are built from the `dborth` forks and
installed into your devkitPro tree. They are not available as packages. The
workflows always use the latest commit of each fork, and so should you: if a
build starts failing after you pull the project, re-run this section against
the latest commits first.

If `$DEVKITPRO` is not writable by your user, run the `make install` steps
with `sudo -E` so your environment variables are preserved.

### libmocha (Wii U only)

Gives the Wii U build access to USB storage through the Mocha CFW component.

```sh
git clone --depth 1 https://github.com/dborth/libmocha.git
cd libmocha && make install && cd ..
```

### libdvm (Wii U only)

Mounts FAT, exFAT and NTFS volumes on USB storage on Wii U. It has
submodules, so the clone must include them:

```sh
git clone --depth 1 --recurse-submodules --shallow-submodules https://github.com/dborth/libdvm.git
cd libdvm && make install && cd ..
```

### libusbhsfs (Switch only)

USB drive support on Switch. Optional: build libgui with `make -f Makefile.switch NX_USB_STORAGE=0` to leave it out.
The ISC build (FAT and exFAT) is the one to use unless you need NTFS or ext and your project can be GPL:

```sh
git clone --depth 1 https://github.com/DarkMatterCore/libusbhsfs.git
cd libusbhsfs && make BUILD_TYPE=ISC install && cd ..
```

The GPL build (`BUILD_TYPE=GPL`, after the dependency step in its README) adds NTFS-3G and lwext4, and then needs
`-lntfs-3g -llwext4` added to `LIBS` in `Makefile.switch`. Snes9x's own license is not compatible with GPL code, so
Snes9x GX should use the ISC build.

### libsmb2 (all platforms, once per platform)

Provides SMB network shares on GameCube, Wii, Wii U and Switch. Build and install it
once for each platform you intend to build for:

```sh
git clone --depth 1 https://github.com/dborth/libsmb2.git
cd libsmb2
make -f Makefile.platform gc_install      # GameCube
make -f Makefile.platform wii_install     # Wii
make -f Makefile.platform wiiu_install    # Wii U
make -f Makefile.platform switch_install  # Switch
```

Every platform builds into the same `build/` directory, so remove it between
platforms (`rm -rf build`) or you will be configuring one platform on top of
another.

## 3. Build the project

Clone the project you want and build it from its root directory:

```sh
git clone --depth 1 https://github.com/dborth/<project>.git
cd <project>
make -f Makefile.wii -j3      # Wii
make -f Makefile.gc -j3       # GameCube
make -f Makefile.wiiu -j3     # Wii U
make -f Makefile.switch -j3   # Switch
make -f Makefile.linux -j3    # Linux
```

Running plain `make` builds all four consoles, so it needs every console dependency
above to be installed; the Linux build is separate (`make linux`). Each platform also has a matching clean target
(`make wii-clean`, `gc-clean`, `wiiu-clean`, `switch-clean`, `linux-clean`, or `clean` for all).

| Project | Wii | GameCube | Wii U | Switch | Linux |
|---|---|---|---|---|---|
| libgui (demo app) | `libgui-wii-demo.dol` | `libgui-gc-demo.dol` | `libgui-wiiu-demo.wuhb` | `libgui-switch-demo.nro` | `libgui-linux-demo` |
| Snes9x GX | `executables/snes9xgx-wii.dol` | `executables/snes9xgx-gc.dol` | `executables/snes9xgx-wiiu.wuhb` | `executables/snes9xgx-switch.nro` | `snes9xgx-linux` |
| FCE Ultra GX | `executables/fceugx-wii.dol` | `executables/fceugx-gc.dol` | `executables/fceugx-wiiu.wuhb` | `executables/fceugx-switch.nro` | `fceugx-linux` |
| Visual Boy Advance GX | `executables/vbagx-wii.dol` | `executables/vbagx-gc.dol` | `executables/vbagx-wiiu.wuhb` | `executables/vbagx-switch.nro` | `vbagx-linux` |

The libgui demo is written to the repository root; the emulators write their console builds to
`executables/` and the Linux binary to the repository root. The Wii U build produces an `.rpx` and packages it into a `.wuhb` for Aroma. The Switch build produces an
`.nro` for the Homebrew Menu.
To install a console build, copy it to your SD card as described in the project's
README (the Wii `.dol` is renamed to `boot.dol` inside `apps/<project>/`).

## Optional: debug logging

Logging is compiled out by default. To enable it, add `-DLOGGING_ENABLED=1`
to the compiler flags. See [Logging](logging.md).

## Troubleshooting

* **`DEVKITPRO` not set**: the console Makefiles stop immediately with that message.
  Set the environment variables from section 1.
* **`Package sdl3 was not found`** or a missing `SDL3/SDL.h` (Linux): install `libsdl3-dev`, or build SDL3 from
  source (section 1). `pkg-config --modversion sdl3` shows which version is found.
* **`libSDL3.so.0: cannot open shared object file`** (Linux): run `sudo ldconfig` after installing SDL3 from source.
* **`glslangValidator: command not found`** (Linux): install `glslang-tools`.
* **`uam: command not found`** (Switch): install `switch-dev`, which provides `uam` and `deko3d`.
* **`cannot find -lusbhsfs`** (Switch): install libusbhsfs (section 2), or build with `NX_USB_STORAGE=0`.
* **`cannot find -lsmb2`, `-lmocha` or `-ldvm`**: the library for that
  platform has not been installed yet (section 2). `libsmb2` is installed
  separately for each platform.
* **`cannot find -lmxml`**: install `ppc-mxml` (the emulators only). On Switch, run the emulator's
  `.github/scripts/build-mxml-switch.sh` instead (section 1).
* **Wii U libraries missing on a Wii or GameCube build**: they are not needed.
  Check you ran the platform-specific Makefile (`make -f Makefile.wii`) rather
  than plain `make`.
