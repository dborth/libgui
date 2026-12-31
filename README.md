<h2>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/dborth/libgui/master/data/meta/logo-dark.svg">
    <img src="https://raw.githubusercontent.com/dborth/libgui/master/data/meta/logo.svg" alt="libgui" width="360">
  </picture>
</h2>

https://github.com/dborth/libgui (Under GPL License)

[API documentation](https://dborth.github.io/libgui/) ·
[Changelog](CHANGELOG.md) ·
[Latest build](https://github.com/dborth/libgui/releases/tag/Pre-release)

libgui is a GUI library for the **GameCube, Wii, Wii U, Switch, and Linux (SteamOS and desktop, through SDL3)**, 
created to help structure the design of a complicated GUI interface, and to enable
an author to create a sophisticated, feature-rich GUI. It was originally
conceived and written after I started to design a GUI for Snes9x GX, and
found libwiisprite and GRRLIB inadequate for the purpose.

libgui powers the GUI of several homebrew emulators, including
Snes9x GX, FCE Ultra GX, Visual Boy Advance GX, and DOSBox Wii. It is a 
single, shared codebase that targets four different consoles from one
source tree - GameCube and Wii share one driver set, while Wii U (GX2) and
Switch (deko3d) each run on modern GPU hardware through a driver set of their
own, but the `GuiElement`/`GuiWindow`/`GuiButton`/etc. class hierarchy your app
is built from is identical on all four. Snes9x GX, FCE Ultra GX, and Visual
Boy Advance GX build for all four consoles and for Linux. The fifth platform, Linux, 
runs on SDL3 through its own driver set, `drivers/sdl`. It was designed to be flexible
and is easy to modify - don't be afraid to change the way it works or 
expand it to suit your GUI's purposes! If you do, and you think your 
changes might benefit others, please share them so they might be added 
to the project!


### Features

* **Five platforms, one codebase.** GameCube, Wii, Wii U, Switch, and Linux builds all
  compile from the same `source/libgui` and application code - no
  `#ifdef`s in your GUI logic. Wii U, Switch, and Linux only differ in using a
  higher-resolution copy of the same art.
* **A real hardware abstraction layer.** Every platform touchpoint
  (video, audio, input, storage, threading, logging) sits behind a small
  set of abstract driver interfaces (see [Architecture](#architecture)
  below), so the core library never includes a platform header.
* **A full widget set.** Buttons, images, text, an on-screen keyboard,
  paged option and file browsers, windows/containers with focus and
  selection navigation, and a trigger-based input-condition system that
  auto-resolves "Accept"/"Cancel" semantics across button layouts.
* **FreeType2-based text rendering** with glyph shaping/caching per
  pixel size, translations read in place from gettext message catalogs
  compiled from `.lang` files by the build (no memory allocated, and a
  damaged catalog is simply not used), and bitmask text styling
  (justification, alignment, underline, strike).
* **PNG image decoding** straight to a platform-native texture, with a
  caller-supplied scratch buffer so decode memory is sized once by the
  app rather than allocated per image.
* **Audio** via fixed one-shot PCM voices plus a single background OGG
  stream, decoded through an integer (Tremor) decoder shared by every
  platform, with separate global music and sound-effect volumes.
* **Storage** - SD, USB, DVD, and network shares behind one
  `FileSystemDriver`, with full hot-plug detection: up to three
  simultaneous USB drives on Wii, Wii U, and Switch, SD Gecko cards on
  GameCube, FAT, exFAT, and NTFS volumes on Wii U USB, FAT and exFAT
  (plus NTFS and ext with the GPL build of libusbhsfs) on Switch USB, and the
  home folder plus whatever removable drives the system has mounted on Linux. See
  [Storage](doc/storage.md).
* **Network shares (SMB)** through libsmb2 on all four consoles,
  mounted as an ordinary `smb:/` device so the rest of the app reads and
  writes it with plain POSIX calls. Connecting is bounded in time and can be
  cancelled by the caller. On Linux, shares are mounted by the operating system
  instead. See [Network shares](doc/network-shares.md).
* **Threading primitives** (`Thread`, `Mutex`, `Cond`) with a
  cooperative stop protocol and an app-exit safety net, so app and
  library code can run background work without touching a platform's raw
  threading API. See [Threading](doc/threading.md).
* **A multi-backend logging framework** with severity levels, runtime
  reconfiguration, and output to the console debug channel, UDP, a USB
  Gecko / USB serial adapter, or a log file - compiled out entirely when
  disabled. See [Logging](doc/logging.md).
* **Consistent input across every controller** - GameCube pad, Wiimote
  (IR pointer, Nunchuk, Classic Controller), Wii U Pro Controller, the
  Wii U GamePad (sticks, buttons, and touch), and on Switch the Pro
  Controller, Joy-Con (a pair, handheld mode, or a single one held
  sideways), and touch screen, and on Linux any SDL gamepad, the keyboard,
  mouse, and touch screen all arrive as the same per-channel input
  snapshot, with adaptive IR pointer smoothing and menu rumble feedback.
  Touch is recognized once, for every platform: taps click on release, drags
  scroll lists with flings, and a tap gives a light haptic pulse. The analog
  stick steps through widgets with an accelerating repeat, or can drive the
  pointer like a mouse.
  See [Input](doc/input.md).
* **A proper application lifecycle** - a single `Platform` object
  reports running/paused/exiting state and hardware events (power and
  reset buttons, the Wii U and Switch HOME menus and close requests, a closed
  window or `SIGTERM` on Linux) the same way on every platform. See [Application lifecycle](#application-lifecycle).


### Supported Platforms

| Platform | Toolchain | Video | Audio | Input | Storage |
|---|---|---|---|---|---|
| GameCube | devkitPPC + libogc2 | GX | AESND | PAD | SD Gecko (slot A/B), SD2SP2, GC Loader, DVD, SMB (Broadband Adapter) |
| Wii | devkitPPC + libogc2 | GX | AESND | WPAD (Wiimote/Nunchuk/Classic/Pro), plus Wii U GamePad support | SD, up to 3 USB, DVD, SMB |
| Wii U | devkitPPC + wut + libwhb | GX2 | AX (sndcore2) | VPAD (GamePad), KPAD/WPAD (Wiimote/Nunchuk/Classic/Pro) | SD, up to 3 USB (FAT/exFAT/NTFS), SMB |
| Switch | devkitA64 + libnx + deko3d | deko3d | audren | Pro Controller, Joy-Con (pair, handheld, or a single one held sideways), touch screen | SD, up to 3 USB (FAT/exFAT, plus NTFS/ext with the GPL libusbhsfs), SMB |
| Linux (SteamOS, desktop) | gcc/clang + SDL3 (3.2 or newer) | SDL_GPU (Vulkan) | SDL3 audio | Any SDL gamepad, keyboard, mouse, touch screen | Home folder, up to 3 removable drives (anything the system mounts under `/run/media` or `/media`) |

Wii U, Switch, and Linux render a separate, higher-resolution asset set (`data/images_hd`, selected in `make/wiiu.mk`,
`make/switch.mk` and `make/linux.mk`). `libgui/` layout code works in one shared coordinate space, 480 units high and as wide as the screen asks for (see below).


### Architecture

libgui's core (`source/libgui/`) never includes `<gccore.h>`, `<gx2/*.h>`,
`<wpad/wpad.h>`, or any other platform header. Everything platform-specific
sits behind a small set of abstract driver interfaces in `source/drivers/`,
composed by a single `Platform` object:

```cpp
class Platform {
public:
    virtual void init(const PlatformConfig& config) = 0; // constructs + initializes every driver
    const PlatformConfig& getConfig() const;         // the config this platform was init()'d with
    virtual void requestExit() = 0;                  // shut down and leave the app; does not return

    virtual AudioDriver* getAudio() = 0;
    virtual VideoDriver* getVideo() = 0;
    virtual InputDriver* getInput() = 0;
    virtual FileSystemDriver* getFileSystem() = 0;
    virtual ThreadDriver* getThread() = 0;
    virtual Logger* getLogger() = 0;                // nullptr when logging is compiled out

    virtual SystemEvent getSystemEvent() = 0;       // None / ShutdownRequested / ResetRequested
    virtual Status getStatus() const = 0;           // Running / Paused / Exiting
    virtual void triggerExit() = 0;                 // move to Status::Exiting
    bool shouldExit();                              // Exiting, or a shutdown event was reported
};
extern Platform* platform; // single global instance, assigned by the app
```

`PlatformConfig` carries the design canvas height, the shape of the screen if the
system can't say, the number of bundled art pixels per design unit, and who the
app is (Linux only: its data folder, window title and version). There is no
canvas width to set: it follows the screen.

```cpp
struct PlatformConfig {
    int canvasHeight = 480;
    DisplayAspect displayAspect = DisplayAspect::Auto; // Auto, Standard (4:3) or Wide (16:9)
    float assetScale = 1.0f;
    const char * appFolder = nullptr;
    const char * appName = nullptr;
    const char * appVersion = nullptr;
};
```

There are five concrete `Platform` implementations - `GameCubePlatform`
and `WiiPlatform` (sharing GameCube/Wii's driver set), `WutPlatform`
(Wii U), `NxPlatform` (Switch), and `SdlPlatform` (Linux) - selected once at startup based on the
build:

```cpp
#ifdef __WIIU__
static WutPlatform platformInstance;
#elif defined(__SWITCH__)
static NxPlatform platformInstance;
#elif defined(__linux__)
static SdlPlatform platformInstance;
#elif defined(HW_DOL)
static GameCubePlatform platformInstance;
#else
static WiiPlatform platformInstance;
#endif
Platform* platform = &platformInstance;
```

That's the only platform branch an app needs to write. Everything else -
`GuiElement::update()`, `GuiImage`, `GuiText`, the file browser, and so
on - talks only to the interfaces below.


#### The driver interfaces

| Interface | Responsibility | GameCube/Wii (`drivers/ogc`) | Wii U (`drivers/wut`) | Switch (`drivers/nx`) |
|---|---|---|---|---|
| `VideoDriver` | Frame lifecycle, screen size/refresh rate/delta time; hands out an `ImageRenderer` (textured quads and triangle meshes; a mesh that keeps being drawn is kept as a GX display list, as GX2 vertex buffers, or in shared GPU memory) and `GlyphRenderer` (glyph quads + solid rectangles) | `OgcVideoDriver` - raw GX, double-buffered XFB | `WutVideoDriver` - GX2 + libwhb's `WHBGfx*` helpers, backed by two small custom GX2 shaders (`Texture2DShader`, `ColorShader`). UI draws are recorded into a list and replayed once for the TV and once for the GamePad, instead of switching render targets on every individual draw | `NxVideoDriver` - deko3d, backed by four GLSL shaders compiled by `uam` at build time. The UI is always rendered at 1920x1080 and the system scales it to the panel in handheld mode, so docking and undocking need no handling. Draws are recorded straight into the frame's command buffer from a per-frame vertex arena, with two frames in flight |
| `AudioDriver` | Fixed one-shot PCM voices plus one background OGG stream | `OgcAudioDriver` - AESND | `WutAudioDriver` - AX (sndcore2), 16 voice slots plus a ring-buffered stereo stream path, mixed to both the TV and the GamePad | `NxAudioDriver` - audren, 16 one-shot voice slots plus a streaming voice, with a thread calling `audrvUpdate()` once per renderer frame |
| `InputDriver` | Polls hardware and produces a per-channel `InputPadData` snapshot each frame, consumed by a persistent `InputController` per channel (which also turns touch into taps and drags); controls rumble, haptic taps and Wiimote orientation | `OgcInputDriver` - PAD (GameCube); the Wii's `WiiInputDriver` derives from it and adds WPAD (Wiimote, Nunchuk, Classic, Wii U Pro Controller), plus Wii U GamePad via the vendored `libwiidrc` | `WutInputDriver` - VPAD (GamePad stick/buttons/touch) and KPAD/WPAD for up to 4 Wiimotes/Nunchuks/Classic/Pro Controllers | `NxInputDriver` - libnx pad for up to four players (Pro Controller, Joy-Con pair, handheld controls, or a single Joy-Con held sideways) and the touch screen on channel 0 |
| `FileSystemDriver` | Storage device enumeration, mount/poll, hot-plug detection, and the network-share driver (`StorageDevice`, `MountResult`, `SmbDriver`) | `WiiFileSystemDriver` / `GameCubeFileSystemDriver`, with `OgcSmbDriver` | `WutFileSystemDriver`, with `WutSmbDriver` | `NxFileSystemDriver` (SD, plus USB through libusbhsfs), with `NxSmbDriver` |
| `ThreadDriver` | Raw thread/mutex/condition-variable primitives | `OgcThreadDriver` - libogc's LWP | `WutThreadDriver` - coreinit's `OSThread`/`OSMutex`/`OSCondition` | `NxThreadDriver` - libnx's `Thread`/`Mutex`/`CondVar` |

On Linux (`drivers/sdl`) every interface is built on SDL3. `SdlVideoDriver` uses SDL_GPU, which runs on
Vulkan, with four GLSL shaders compiled to SPIR-V at build time; a frame is recorded on the CPU and sent to the GPU
in one go, since SDL_GPU does not allow copies inside a render pass. The window is borderless fullscreen at the
desktop's resolution (Game Mode's own on SteamOS), or a 1280x720 window with `LIBGUI_WINDOWED=1` set; F11 switches.
SDL chooses the display protocol: Wayland where the compositor supports `fifo-v1`, otherwise X11 (XWayland on a
Wayland desktop). The `SDL_VIDEO_DRIVER` environment variable (`wayland` or `x11`) overrides it.
`SdlAudioDriver` is a software mixer on SDL's audio callback. `SdlInputDriver` reads up to four gamepads in SDL's
standard layout (south is A), plus the keyboard, mouse and touch screen on channel 0. `SdlFileSystemDriver` reports
the home folder and the removable drives the system has mounted; network shares are the operating system's job there
(mount them in the desktop or with fstab), so `SdlSmbDriver` never connects. `SdlThreadDriver` is POSIX threads.
In Steam's Game Mode gamescope turns a finger into a mouse click unless it is told otherwise, so `SdlGamescopeTouch`
has it pass real touches through.

The `Logger` (see [Logging](doc/logging.md)) is owned by `Platform` alongside
these drivers and fans each log line out to a set of `LoggingDriver`
backends.

The UI is laid out on a design canvas that the video driver places on the
output, so widget positions and sizes are expressed in the same units on every
platform. A unit is square on screen. The canvas is 480 units high; it is 640
wide on a 4:3 screen and 856 on a 16:9 one (other window shapes on Linux fall in
between or get bars). Lay out from `getScreenWidth()`, or by alignment, rather
than from a fixed width.

| Output | Canvas | Pixels per unit (x, y) |
|---|---|---|
| Wii / GameCube 4:3 | 640x480 | 1, 1 |
| Wii / GameCube 16:9 | 856x480 | 0.75, 1 |
| 720p | 856x480 | 1.5, 1.5 |
| 1080p | 856x480 | 2.25, 2.25 |

On 16:9 the canvas overhangs the screen by one unit at each side. Positions and
sizes that are multiples of 4 land on whole pixels on every output above. The
Wii and Wii U report the screen's shape; a GameCube can't, so set
`displayAspect` for a 16:9 TV. On Wii U the canvas takes the TV's shape, and a
4:3 TV leaves bars at the sides of the GamePad.

Text is rasterized for each axis (`getTextScaleX()`/`getTextScaleY()`), so it
keeps its proportions where pixels are wide.


#### Application lifecycle

`Platform` gives an app one consistent way to find out that it should stop,
pause, or reset, regardless of platform:

* `getStatus()` returns `Status::Running`, `Status::Paused`, or
  `Status::Exiting`. On Wii U and Switch the status is `Paused` whenever the
  app is not in the foreground (for example while the HOME menu is up, or on
  Switch while the console is asleep); the video drivers skip their work while
  paused (and on Wii U and Switch so does the audio driver: the Switch driver holds its voices and the stream until the app is back), and the app keeps running. On Linux, `Paused` means the window is minimized or hidden. Once the OS asks the app to close, or the app calls
  `triggerExit()`, the status becomes `Exiting` and stays there. If the
  OS closes the app after it has already lost the foreground (Wii U and Switch), the status is `Closed` instead:
  only clean up and exit. `isExiting()` covers both.
* `setSaveHandler()` (Wii U and Switch) registers a function called as the foreground is about to be taken away,
  the last chance to write to storage.
* `getSystemEvent()` reports hardware/OS events: `ShutdownRequested`
  (the power button on the console or a Wiimote on Wii; a close/standby
  request from Cafe OS on Wii U; the exit request from the Switch's applet
  manager; a closed window, Ctrl-C or `SIGTERM` on Linux) and `ResetRequested` (the reset button,
  Wii only - soft-reset and keep going). GameCube has no hardware event
  source and always reports `None`.
* `shouldExit()` is true once either `Status::Exiting` is set or a
  shutdown event has been reported, so a main loop only needs to check
  one thing.
* `requestExit()` shuts every driver down and then ends the app the way
  the platform expects: Wii U asks Cafe OS to return to the system menu
  (or loader) and waits for the app to leave the foreground before
  exiting; Wii performs an IOS power-off when a power button started the
  exit, and otherwise exits normally; GameCube exits; Switch exits back to
  whatever launched the app (the Homebrew Menu); Linux ends the process. It does not return.

Background threads must be stopped before `requestExit()` - see
`Thread::JoinAll()` under [Threading](doc/threading.md). The demo's `main()`
shows the intended order:

```cpp
PlatformConfig config;
#if defined(__WIIU__) || defined(__SWITCH__) || defined(__linux__)
config.assetScale = 2.25f; // data/images_hd, drawn for 1080p
#endif
platform->init(config);
// ... set up fonts, audio, the device-checking thread, run the menus ...
platform->getInput()->haltRumble(); // motors off, and kept off
Thread::JoinAll();
platform->requestExit();
```


#### Repository layout

```text
libgui/
├── Makefile                   # make wii|gc|wiiu|switch|linux
├── make/                      # per-platform build rules, dispatched by the top-level Makefile
├── doc/                       # topic guides (also included in the doxygen docs)
├── data/                      # images (GameCube/Wii), images_hd (Wii U/Switch/Linux), fonts, sounds, lang (bin2o'd into the builds)
│   └── meta/                  # Wii U .wuhb icon/splash assets, Switch .nro icon
└── source/
    ├── demo.cpp / demo.h      # entry point / app template
    ├── theme.cpp              # template theme: GuiThemeInit(), the application's look (see doc/theming.md)
    ├── menu.cpp / menu.h      # template menu screens (not part of the library itself)
    ├── filebrowser.cpp/.h     # storage file browser built on GuiFileBrowser
    │
    ├── drivers/               # ---- Platform Abstraction Layer ----
    │   ├── Platform.h, VideoDriver.h, AudioDriver.h, InputDriver.h,
    │   │   FileSystemDriver.h, ThreadDriver.h   # the abstract interfaces
    │   ├── SmbDriver.h                          # network-share interface (owned by FileSystemDriver)
    │   ├── safestr.h                            # bounded string/path helpers that report truncation
    │   ├── Logger.h/.cpp, LoggerFile.h/.cpp     # logging framework + the generic file backend
    │   ├── Thread.h/.cpp, Mutex.h/.cpp, Cond.h/.cpp   # RAII wrappers app/core code uses directly
    │   ├── InputController.h/.cpp   # per-channel logical controller (repeat/orientation/scroll logic, touch gestures)
    │   ├── InputData.h, Time.h, OneEuroFilter.h   # input snapshot, monotonic timing, pointer smoothing filter
    │   ├── InputTouch.h, TouchGesture.h/.cpp      # touch: following the finger, and recognizing taps and drags
    │   │
    │   ├── ogc/                # GameCube + Wii implementation (video, audio, input, threads,
    │   │   │                   #   SMB, and the SysReport/UDP/USB Gecko logging backends)
    │   │   ├── wii/            # WiiPlatform, WiiInputDriver, WiiFileSystemDriver, WiiUsbMulti, libwiidrc
    │   │   └── gamecube/       # GameCubePlatform, GameCubeFileSystemDriver
    │   ├── wut/                # Wii U implementation (video, audio, input, threads, storage, SMB,
    │   │   │                   #   USB hot-plug probe, libdvm glue, CP932 file-name decoding, and the
    │   │   │                   #   OSReport/UDP/USB serial logging backends)
    │   │   └── shaders/        # the GX2 shader plumbing
    │   └── nx/                 # Switch implementation (deko3d video, audren audio, pad/touch input,
    │       │                   #   threads, SD/libusbhsfs storage, SMB, svc/UDP logging backends)
    │       └── shaders/        # the deko3d GLSL shaders, compiled by uam at build time
    │   └── sdl/                # Linux implementation (SDL_GPU video, SDL audio, gamepad/keyboard/mouse/touch
    │       │                   #   input, POSIX threads and storage, stderr/UDP logging backends)
    │       └── shaders/        # the GLSL shaders, compiled to SPIR-V by glslangValidator at build time
    │
    ├── libgui/                 # ---- Platform-agnostic core UI library ----
    │   ├── Gui.h                       # umbrella header; alignment/state/scroll enums
    │   ├── GuiElement, GuiWindow, GuiButton, GuiImage, GuiImageData,
    │   │   GuiText, GuiTextRenderer, GuiTextTranslator, GuiTrigger
    │   ├── GuiSound, GuiSoundOggPlayer
    │   ├── GuiTooltip                  # a label in a bubble beside a highlighted control
    │   ├── GuiScrollTouch, GuiScroll.h   # touch scrolling for a list of rows with a scrollbar
    │   └── ...
    │
    └── widgets/                # ---- Widgets built on the core (owned by the application) ----
        ├── GuiWidgets.h                # umbrella header for the widgets below
        └── GuiFileBrowser, GuiOptionBrowser, GuiKeyboard
```

`menu.cpp`/`menu.h` and `filebrowser.cpp`/`.h` build the actual template
screens (settings, storage file browser, network share) on top of the core
library and are explicitly *not* part of the library itself - they're a
recommended pattern to build from, not a hard dependency.

`source/libgui/` is the core: it includes no application header and no asset
list, so applications can share it unchanged. `source/widgets/` holds the
widgets built from it (file and option browsers, keyboard). Widgets may use
application data and assets, so they belong to the application and may differ
between applications; include `widgets/GuiWidgets.h` to use them.


### Guides

Topic guides, each readable here on GitHub and included in the
[API documentation](https://dborth.github.io/libgui/):

* [Building](doc/building.md) - Toolchain, dependencies and build steps for all four consoles and Linux
* [Storage](doc/storage.md) - SD, USB, DVD and network devices, hot-plug and mounting
* [Network shares (SMB)](doc/network-shares.md) - Connecting to an SMB share as an ordinary `smb:/` device
* [Input](doc/input.md) - Controllers, the input snapshot, touch, rumble and pointer smoothing
* [Audio](doc/audio.md) - One-shot voices, the OGG stream and volume categories
* [Threading](doc/threading.md) - Thread, Mutex, Cond and the cooperative stop protocol
* [Logging](doc/logging.md) - The multi-backend logger and its configuration
* [Theming](doc/theming.md) - `GuiThemeInit()`, the theme fields and the style recipes


### Building

libgui, Snes9x GX, FCE Ultra GX, Visual Boy Advance GX, and DOSBox Wii share one toolchain
and one set of dependencies, so there is a single build guide for all of them:
**[Building](doc/building.md)**. It covers installing devkitPro and `libogc2`
(GameCube/Wii), `wut` (Wii U) or libnx (Switch), or the SDL3 development files (Linux), and building `libsmb2`
(the consoles),
`libmocha` and `libdvm` (Wii U) from the `dborth` forks, and libusbhsfs (Switch, optional, from upstream).

Once the dependencies are installed, from the repository root:

```sh
make wii    # Wii  -> executables/libgui-wii-demo.dol
make gc     # GameCube -> executables/libgui-gc-demo.dol
make wiiu   # Wii U -> executables/libgui-wiiu-demo.wuhb
make switch # Switch -> executables/libgui-switch-demo.nro
make linux  # Linux -> executables/libgui-linux-demo (needs only SDL3 and a host compiler, no devkitPro)
make                    # builds the four consoles (not Linux; use `make linux`)
```

Each Makefile builds the same `source`, `source/drivers`,
`source/libgui` and `source/widgets` trees, adding only the directories for its platform:
`drivers/ogc` plus `drivers/ogc/wii` or `drivers/ogc/gamecube` for Wii and
GameCube, `drivers/wut` plus `drivers/wut/shaders` for Wii U, `drivers/nx` for Switch, and `drivers/sdl` for Linux.

To enable logging, add `-DLOGGING_ENABLED=1` to the build's compiler flags
(see [Logging](doc/logging.md)).

The GitHub Actions workflow builds all five platforms on every push, deploys
the doxygen documentation to GitHub Pages, and keeps a rolling pre-release
with the latest `.dol`, `.rpx`, `.wuhb`, `.nro`, and Linux builds. It is also the most
up-to-date reference for the build steps.


### Quickstart

Start from the supplied template example (`source/demo.cpp`). It shows the
full startup and shutdown sequence: create the platform, size the image
decode scratch buffer, create the font renderer and string table, start audio
and the storage device-checking thread, run the menus, then join background
threads and exit. For more advanced uses, see the source code for Snes9x GX,
FCE Ultra GX, Visual Boy Advance GX, and DOSBox Wii - all of which build their
menu system on top of the latest libgui.


### Contact

If you have any suggestions for the library or documentation, or want to
contribute, please visit the libgui website:
https://github.com/dborth/libgui


### Documentation

The API reference is generated with doxygen from the source and this README,
and published at https://dborth.github.io/libgui/

This covers both the core GUI classes (`source/libgui`) and the platform
driver layer (`source/drivers`), including the GameCube/Wii (`ogc`), Wii U
(`wut`), Switch (`nx`), and Linux (`sdl`) driver implementations.


### Credits

This library was wholly designed and written by Tantric. Thanks
also to the authors of GRRLIB and libwiisprite for laying the foundations.
Thanks to mvit for the artwork and Peter de Man for the music used in the
template. Thanks to FIX94 for `libwiidrc`, letting a Wii app use a Wii U
GamePad, and to DarkMatterCore for `libusbhsfs`, which gives the Switch
build USB storage.


### Update History

See [CHANGELOG.md](CHANGELOG.md) for the full, version-by-version history.

**[Unreleased]** adds Switch support (deko3d video, audren audio, libnx pad and
touch input, SD and USB storage, SMB network shares, logging), built as a homebrew `.nro` from
the same source tree as the other three consoles; and Linux support for SteamOS
and desktop distributions (SDL_GPU video, SDL audio and input, POSIX threads and
storage). See [Architecture](#architecture) above.

**[2.01 - October 1, 2026]** batches Wii U UI drawing into one TV pass and one
GamePad pass per frame instead of switching render targets on every draw
(menu frame rate on Wii U roughly doubled in testing), adds a higher-
resolution Wii U asset set with `PlatformConfig::assetScaleX/Y`, fixes text
scrolling and Wiimote/GamePad pointer angle math, and improves UDP and USB
Gecko logging reliability. `Platform::init()` now takes a `PlatformConfig`
instead of separate width/height parameters - see [Architecture](#architecture) above.

**[2.00 - September 23, 2026]** adds full Wii U support (GX2 video, AX audio, VPAD/
KPAD input, FSA-based SD storage, USB storage with libdvm), a GameCube build,
network shares, multi-drive USB with full hot-plug, and a logging framework -
all made possible by refactoring the library behind a proper hardware
abstraction layer. See [Architecture](#architecture) above and the changelog
for the complete list of changes.
