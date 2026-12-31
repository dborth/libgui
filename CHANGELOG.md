# Changelog

All notable changes to libgui are documented here. Versions follow
`MAJOR.MINOR`; dates are approximate, taken from the commit history.

## [Unreleased]

* Fixed a button staying enlarged when the D-pad moved the highlight off it after a pointer had been over it
* `GuiTooltip`: a short label in a bubble beside a control, shown after it has been pointed at or highlighted for
  half a second. Set one with `GuiButton::setTooltip()`, or `.tooltip("...")` on a `ui.button()`. It is drawn over the
  rest of the screen by the root `GuiWindow`; the demo's Settings tiles have one each
* `VideoDriver` can draw to one output at a time (`getOutputCount()`, `getOutputView()`, `setDrawOutput()`), so
  pixel-exact drawing can fit the Wii U's TV and GamePad separately
* Sideways navigation (`GuiNavigate`) stays in its row, moves to the next or previous row at the end of one, and wraps
  from the last item to the first
* A D-pad press puts the stick's pointer away at once
* The menu preview has a `stick` script command
* The pointer images are cropped to the hand (40x56, 80x112 HD), about a quarter of the texture memory

## [4.00] - December 24, 2026

### New platforms

**Switch: the libgui demo builds as a homebrew `.nro`** (`drivers/nx`, `Makefile.switch`)
* `NxPlatform`: the libnx applet lifecycle (`appletMainLoop()` pumped once per frame by `getSystemEvent()`, focus
  changes become `Status::Paused`, the exit request becomes `ShutdownRequested`).
* `NxVideoDriver`: deko3d. The UI is always rendered at 1920x1080 and the system scales it to the panel in handheld
  mode, so docking needs no handling; `data/images_hd` is used, as on Wii U. Four GLSL
  shaders (`drivers/nx/shaders`) are compiled by `uam` at build time and linked in. Draws are recorded straight into the
  frame's command buffer from a per-frame vertex arena, two frames in flight; textures and meshes are sub-allocated from
  shared memory blocks (`NxGpuHeap`) and a texture or mesh freed while a frame may still use it is held back until that
  frame retires. The end of the shader code block is left unused, as a GPU hardware bug makes it unusable for shaders.
* `NxAudioDriver`: audren. 16 one-shot voices and the OGG stream, with a thread calling `audrvUpdate()` per renderer
  frame. The PCM assets are big-endian 16-bit (as the Wii and Wii U play them natively) and are byte-swapped as they are
  copied into the audio memory pool. The one-shot voices and the stream are held while the app is out of the foreground
  (the app is not suspended there, so audren would otherwise keep playing behind the HOME menu) and resume on return.
* `NxInputDriver`: libnx pad for up to four players, and the touch screen on channel 0. A pad is reported as one of four
  new hardware profiles, by what is connected to it: `INPUT_HW_SWITCH_PRO`, `INPUT_HW_SWITCH_JOYCONS` (a pair, or the
  console's own controls in handheld mode), `INPUT_HW_SWITCH_JOYCON_L` and `INPUT_HW_SWITCH_JOYCON_R` (a single Joy-Con,
  held sideways: its buttons are named by where they are then, right is A, bottom B, top X and left Y, SL and SR are L
  and R, and the stick is turned with it, and also reported as direction buttons in that profile only). Each profile
  reports its controller's battery in the new `hw_battery_level` and `hw_charging` fields of `InputPadData`. `INPUT_HW_MAX` is now 10. Touch stays out of the profiles and is reported
  as a touch point (see **Touch** below).
* `NxFileSystemDriver`: SD (`sdmc:/`), up to three USB drives through libusbhsfs (optional, `NX_USB_STORAGE`), and SMB.
  `invalidateStorageDevice()` releases a USB slot (libusbhsfs has no per-device remount), so a drive that is pulled or
  fails to open drops out of the device list at once, and the next poll takes it back if it is still mounted.
  `NxSmbDriver` is `WutSmbDriver` with the network brought up through nifm (`NxNetwork`, shared with the UDP log backend).
* Logging: `NxLoggerSvc` (`svcOutputDebugString`, the `OSReport` slot) and `NxLoggerUdp`; the file backend is generic.
* `Time.h` gains the Switch's 19.2 MHz counter. `NxSwitch.h` wraps `<switch.h>`: libnx has types called `Thread`, `Mutex`
  and `AudioDriver`, which are renamed on the way in so they do not collide with libgui's classes.
* Runs on hardware. The emulator ports (Snes9x GX, FCE Ultra GX, Visual Boy Advance GX) build for Switch on this driver
  set. The CI workflow builds the Switch demo with the other three platforms and publishes its `.nro` with them.

**Linux: the libgui demo builds for SteamOS and desktop Linux** (`drivers/sdl`, `Makefile.linux`)
* `SdlPlatform`: SDL3 owns the event queue, emptied once per frame by `getSystemEvent()` (and by the input driver's
  `update()`). Closing the window, Ctrl-C and SIGTERM (how Steam stops a game) become `ShutdownRequested`; a minimized or
  hidden window is `Status::Paused`.
* `SdlVideoDriver`: SDL_GPU on Vulkan. Borderless fullscreen at the desktop's resolution (the screen's own under Game
  Mode), or a 1280x720 window with `LIBGUI_WINDOWED=1`; F11 switches. `data/images_hd` is
  used, as on Wii U and Switch. Four GLSL shaders (`drivers/sdl/shaders`) are compiled to SPIR-V by `glslangValidator`
  at build time and linked in. A frame is recorded on the CPU (SDL_GPU forbids copies inside a render pass) and sent in
  one go; textures and meshes can be made and freed from any thread, and one freed while a frame is being recorded is
  held back until that frame has been sent.
* `SdlAudioDriver`: a software mixer on SDL's audio callback. 16 one-shot voices (the big-endian PCM assets are
  byte-swapped as they are copied in) and the OGG stream, converted to the 48 kHz stereo output by an SDL audio stream.
  With no audio device the driver is inert instead of failing.
* `SdlInputDriver`: up to four SDL gamepads, reported as the new `INPUT_HW_GAMEPAD` profile (south is A), and the keyboard
  and mouse as the new `INPUT_HW_KEYBOARD` profile on channel 0. The mouse is a pointer from its first movement until
  the next gamepad or key press. The touch screen is read as a `TouchPoint` on channel 0 (SDL's own touch-to-mouse
  conversion is turned off). Rumble goes through `SDL_RumbleGamepad()` with the same tick, tap and cap timing as the
  other drivers.
* `SdlFileSystemDriver`: the home folder is the SD slot, and removable drives are whatever the system has mounted under
  `/run/media` or `/media`, up to three, in attach order, polled for hot-plug. `SdlSmbDriver` never connects: network
  shares are the operating system's job on Linux, and the network share screen says so.
* `SdlThreadDriver`: POSIX threads. Priorities are advisory and stacks are never smaller than 256 KB.
  `suspend()`/`resume()` use a signal.
* `Time.h` reads `CLOCK_MONOTONIC` on Linux. The CI matrix gains a Linux build, with SDL3 built from source.
* Handheld controls merge onto player 1 (`SdlInputAssign.h`); pads take Steam's player order; mouse wheel,
  F1, Shift and `INPUT_BTN_ESCAPE`; the home folder is `DEVICE_HOME_DIR` and `PlatformConfig::appFolder` moves app data
  and settings to the XDG folders; drives are named by their label; frames are paced where presenting does not wait for
  vsync. Fixed a data race between the device thread and the menu in `SdlFileSystemDriver`.

### Breaking

**The design canvas follows the screen's shape, and its units are square** (`drivers/ViewTransform.h`)
* `getScreenWidth()` is 856 on 16:9 (640 on 4:3, as before). Layouts built from fixed 640-wide coordinates no longer
  fill a widescreen. Previously the 640x480 canvas was stretched to fill each output.
* `VideoDriver::init()` takes a `DisplayAspect`; `PlatformConfig::displayAspect` sets it (needed for a 16:9 TV on
  GameCube).
* `PlatformConfig::canvasWidth` is gone (the width follows the screen), and `assetScaleX`/`assetScaleY` are one
  `assetScale`, 2.25 for the HD set. A bitmap's design size is its pixel size divided by it, so HD art is sized
  and drawn for 1080p.
* Text is rasterized per axis: `GuiTextRenderer` takes `scaleX, scaleY` (`getTextScaleX()`/`getTextScaleY()`).
* `TouchMapToCanvas()` takes the `ViewTransform` in place of a canvas size.
* Art with widescreen correction drawn into it now looks narrow and needs exporting again with true proportions.

**Touch no longer synthesizes an A button press on touch-down**
* A touch used to raise A (and, on Wii U, the GamePad's A in its hardware profile) when the finger went down, so it
  clicked before it was known whether it was a tap or a swipe, and a game could be driven by it. A tap now clicks when
  the finger lifts, and touch is never in a hardware profile. An application that read the A button to detect a touch
  should read `controller->touch()` instead (`tapped`, `began`).

**`FileSystemDriver::getPath()` returns `bool`**
* All four overloads return false, with the buffer emptied, when the path does not fit, instead of truncating it (a cut
  path names a different file). They are `warn_unused_result`, so a caller that ignores the result is flagged.

### Added

**Touch: taps, drags and flings, recognized once for every platform** (`drivers`, `libgui`)
* A touch driver now reports the primary finger as a `TouchPoint` (position in design-canvas pixels and a phase) in
  `InputPadData::touch`, with `touchHw` naming the screen's hardware profile, instead of faking a pointer and an A
  button. `InputTouch.h` has `TouchMapToCanvas()` (the one place a panel is scaled onto the canvas) and
  `TouchTracker`, which follows the first finger and ignores the others until all are up. The Wii U GamePad and the
  Switch touch screen use them.
* `TouchRecognizer` (`TouchGesture.h`, no platform code, tested on a PC) tells a tap from a drag and gives the
  `InputController` a `touch()` gesture: edges, position, deltas, release velocity. `claimDrag()` lets one widget own
  a drag, `swallowTap()` marks a touch as already used, and `touchTuning()` holds the thresholds.
* The legacy pointer follows the gesture, so existing widgets need no change: the pointer shows while the finger is
  down and undecided, a tap presses A when the finger lifts (never on touch-down), and a drag hides the pointer.
  `GuiButton` clears a touch hover when the pointer goes, and no longer rumbles for a touch hover.
* `GuiScrollTouch` and `GuiScroll.h`: touch scrolling for a list of rows with a scrollbar. Drag to scroll by rows, fling
  to coast, put a finger down to stop (and not click), and hold the scrollbar's thumb from touch-down.
* `Haptic::Tap` and `InputDriver::pulse(channel, kind, sourceHw)`: a light pulse for a tap, sent only to the device
  that was touched. `Haptic::Hover` is the existing tick; `GuiButton` and `GuiElement::pulseTap()` give the tap pulse.
  Dragging gives none.
* `test/` gains `touch_test` and `scroll_test`.

**Text is hinted and positioned to a third of a pixel** (`GuiTextRenderer`)
* Glyphs are rasterized with hinting on, which sharpens small text without changing its spacing, and each is drawn from
  a bitmap rasterized at its sub-pixel offset. This needs a hinted font; the demo ships a new one.
* Where pixels are much wider than a design unit (Wii and GameCube on 16:9), glyphs are rasterized with square pixels and
  drawn at their exact positions, so letters are spaced evenly.

**Network shares can point at a folder** (`SmbDriver`)
* `SmbShareInfo::share` may name a folder inside the share (`"Files/roms"`), which then becomes the top of `smb:/`.
  `connect()` returns `ConnectFailed` if the folder does not exist. `SplitSmbShare()` splits the setting.

**Network share connects are bounded and can be cancelled** (`SmbDriver`, `OgcSmbDriver`, `WutSmbDriver`, `NxSmbDriver`)
* `SmbConnectResult` gains `TimedOut` (the server never answered) and `Cancelled`. The share connect is asynchronous and
  polled in 100 ms slices, and gives up after 15 seconds; bringing the network up is bounded too (10 s on Wii, 15 s on
  Wii U, where `ACConnectAsync()` replaces the blocking `ACConnect()`, and on Switch). Once connected each request has a
  30 second timeout, and `disconnect()` allows 2 seconds per exchange so a vanished server cannot stall app exit.
* `SmbDriver::setCancelCheck()` installs a `bool (*)(void)` that a blocking `ensureNetworkUp()`/`connect()` polls about
  ten times a second; returning true aborts with `Cancelled`. `supportsCancel()` tells a UI whether to offer a Cancel
  button. GameCube's DHCP wait cannot be interrupted, so there the cancel applies once the network is up.

**The analog stick can drive the pointer** (`InputController`)
* `SetStickPointerEnabled()` / `InputController::setStickPointer()`: in a menu the left stick moves the pointer like a
  mouse (speed grows with the square of the deflection, up to 480 canvas pixels per second) and the D-pad still steps
  through widgets. It takes over a pointer that is already showing from where it is, and keeps its own for 3 seconds
  after the stick is released. Off by default.

* **Wii U and Switch:** `Platform::setSaveHandler()`, `Status::Closed` and `Platform::isExiting()`, so an app can save
  before the OS takes the foreground away. On Switch the app is no longer suspended in the background:
  `getSystemEvent()` waits there instead.
* `GuiOptionBrowser`: card layout with a draggable scrollbar thumb and touch scrolling.
* **Battery:** `hw_battery_level`/`hw_charging` are filled for Wiimotes and the GamePad, and the Switch reports only
  the Joy-Con that are attached.

**Display-name and string helpers**
* `safestr.h`: `FormatString()` and `CopyString()` bound a string or path and report truncation; `CopyString()` cuts on a
  UTF-8 character boundary.
* `FileSystemDriver::nameToDisplay()` converts a raw directory-entry name to UTF-8 for display. On Wii U,
  `WutFileSystemDriver` decodes the CP932 (Shift-JIS) names the FSA returns for Japanese software
  (`WutFilename.h`, `WutNameToUtf8()`).

**`GuiGlyph` PlayStation symbols**
* `GLYPH::SYMBOL_CIRCLE`, `SYMBOL_CROSS`, `SYMBOL_SQUARE` and `SYMBOL_TRIANGLE` draw the DualShock face buttons.

### Changed

**Analog stick navigation: thresholds and an accelerating repeat**
* The stick's single 0.2 deadzone is replaced by hysteresis: a direction engages at 39% of travel and releases at 20%,
  and once held the other axis must lead by 25% to take over. A fresh push fires immediately.
* Repeat speeds up while a direction is held. D-pad and buttons: 0.2 s initial delay (was 0.3 s), then 0.08 s per step
  falling to 0.012 s over one second (was a constant 0.05 s). Stick: 0.3 s, then 0.12 s falling to 0.04 s over 1.5 s.

**App exit no longer hangs on a stuck thread**
* `Thread::JoinAll(timeoutMs = 2000)` asks every thread to stop at once and waits at most `timeoutMs` in all; a thread
  still running then is abandoned (`Thread::abandon()`) instead of waited for forever. New `Thread::join(timeoutMs)`
  and `ThreadDriver::joinThreadTimeout()` (`LWP_TimedJoinThread` on Wii/GameCube; polling `OSIsThreadTerminated` on
  Wii U, whose `OSJoinThread` has no timeout).
* `Thread::start()` now clears the stop flag before the thread is created. It was cleared afterwards, so a thread
  restarted after `requestStop()` could see the stale flag, and a stop requested right after the start could be lost.
* `InputDriver::haltRumble()` (and `stopAllRumble()`) stops every motor and keeps them off; the demo calls it before
  `JoinAll()`.

**Wii U USB: devices with nothing to mount are not probed again**
* `dvmWutMountVolumeEx()` reports `DVM_WUT_MOUNTED`, `NO_DEVICE`, `UNMOUNTABLE` or `ERROR`. A readable device with no
  recognised partition (for example a drive formatted by the Wii U) is marked unmountable and left alone until the USB
  hardware changes; other failures keep the quick retries followed by a slow backoff.
* `ScanUsbHardwareSignature()` returns whether the scan worked, and a failed scan no longer reads as every drive being
  unplugged. Slot state is guarded by a mutex, and the mount and the volume-label lookup run without holding it. A
  volume's label is read once per mount.

* **Wii and Wii U:** a Wiimote's buttons and pointer keep working with a Classic Controller plugged in, and it is not
  treated as sideways with any extension.
* **Wii U:** the background music resumes by itself after losing the foreground.
* **GameCube:** a pad's motor is always stopped once nothing wants it running.

**Linux support: changes to shared code**
* `StorageDevice::prefix` is 256 bytes instead of 32, since on Linux it holds a mount point's full path
  (eg. `/run/media/deck/<uuid>/`). The other drivers are unaffected.
* `GuiTextRenderer` initializes FreeType with `FT_Init_FreeType()` when built with `-DLIBGUI_SYSTEM_FREETYPE` (as
  `Makefile.linux` does), since a system FreeType does not export the module classes the console builds register
  directly.

**Wii U: rotated images keep their own texture coordinates**
* `Texture2DShader`: rotated quads carry their own texture coordinates (a separate buffer), and up to 256 rotated draws
  fit in a frame (was 64).

**The documentation covers the Switch**
* The README (features, supported platforms, the driver table, application lifecycle, repository layout, credits), the
  guides (`building`, `storage`, `network-shares`, `input`, `audio`, `logging`, `threading`) and the Doxygen pages
  describe the Switch alongside GameCube, Wii and Wii U. `doc/building.md` gains the Switch's `DEVKITA64` setting, the
  `mxml` build the emulators need there, and the Switch output names.

### Fixed

* Images decoded to a `maxw`/`maxh` box keep their proportions on Wii U and Switch instead of being drawn
  a third too wide. `GuiImageData::decodeWidthForBox()` gives the `maxw` that lets one fill a box.
* Fully transparent pixels take the color of their visible neighbors when a PNG is decoded, so scaled or rotated
  images no longer have light fringes.
* `GuiKeyboard` shows the end of a text too long for its field, Backspace removes a whole UTF-8 character, and typing
  stops at the keyboard's own buffer size when the caller's is larger.
* A `GuiElement` destroyed before its `GuiWindow` removes itself from it, so the window never holds a dead pointer.
* `GuiButton` keeps its hover state while another controller's pointer is still on it.
* GameCube and Wii: an off-by-one in the orthographic projection.
* FreeType text measurement and drawing use the same glyph advances, with fractional positions on Wii U.

## [3.01] - November 18, 2026

### Changed

**Translations are compiled at build time and read in place**
* `GuiTextTranslator` no longer parses text, builds a list or allocates memory. The `.lang` files (a plain-text subset of
  the gettext PO format, still edited the same way) are compiled by the build with `msgfmt` into standard gettext message
  catalogs (`.mo`), which are linked into the program, and `loadLanguage()` uses a catalog where it lies: no `new`,
  `malloc` or `strdup` (the old loader made about three allocations per message, around 1,200 per language load), no
  string copies, and no state on the heap to be overwritten. Build requirement: `msgfmt` (GNU gettext); see
  `doc/building.md`.
* Lookup is exact. A message ID is found by binary search of the catalog's sorted IDs and compared byte for byte; it used
  to be found by a 32-bit hash that was never checked against the ID, so two IDs that hashed alike (or a file or game
  name that happened to hash like a message) would have been given the wrong text.
* A catalog is checked once when it is loaded (magic number and byte order, revision, counts, every offset and length
  inside the data, every string terminated and free of embedded NULs, IDs in strictly ascending order). One that fails
  any check is not used at all; the translator then has no catalog and returns the English text. A translation that is
  empty or not valid UTF-8 is not returned (the English text is, and the rest of the catalog is unaffected). A lookup
  never reads outside the catalog, whatever its bytes. Both are covered by `translator_test`, which truncates a catalog
  at every length and flips bits in every byte under AddressSanitizer and UndefinedBehaviorSanitizer, and by a
  ThreadSanitizer run.
* `loadLanguage()` and `clear()` may run while other threads look text up; a lookup that overlaps the switch returns the
  English text once rather than waiting. The catalog must stay in memory for the life of the program (embedded data does).
* `loadLanguage(buffer, size)` takes the compiled catalog (`xx_mo`, `xx_mo_size`), and English is the absence of one:
  `clear()`. The empty `data/lang/en.lang` is gone (`msgfmt` writes nothing for a file without translations). The
  `%.lang.o` build rule became `%.mo : %.lang` (msgfmt) and `%.mo.o`. The rule puts a `charset=UTF-8` header in
  front of each file as it compiles it (newer msgfmt refuses non-ASCII text without one, and the `.lang` files have none)
  and drops any CRs that git on Windows may have added.
* The translator is `constexpr`-constructible and trivially destructible, so the one instance (`textTranslator`, now
  defined in `GuiTextTranslator.cpp` rather than `GuiText.cpp`) is constant-initialized and needs no special storage.


**Wii input is a subclass of the GameCube driver**
* `OgcInputDriver` is now the GameCube driver and the shared per-frame machinery (channel loop, merging per-hardware
  state, menu rumble). Everything Wii-only (Wiimote, Nunchuk, Classic/Pro Controller, the Wii U GamePad, the rumble
  setting) moved to `WiiInputDriver` (`drivers/ogc/wii/`), which `WiiPlatform` creates; `GameCubePlatform` still creates
  a plain `OgcInputDriver`. `OgcInputDriver.cpp` no longer contains any `HW_RVL` code: a console with more hardware
  overrides `initHardware()`, `scanHardware()`, `readChannel()`, `isSystemRumbleAllowed()` and `driveRumble()`.


### Added

* `Tr()` returns the translation in place, `TrMessage` shows a message once, `GuiText::setFormat` is for a label, 
  `TrFormat` is printf for translated messages.
* `GuiText::setRawText()`: shows text exactly as given, for what is not a message ID (file and game names, text the user
  typed, numbers, anything already translated). It is never looked up, so it cannot be mistaken for a message, it is not
  changed when the language changes (`resetText()` skips it), and it keeps no message ID: it uses the same single
  allocation as translated text, with an empty ID in it.
* `data/lang/README.md` describes the `.lang` format and how a language is added.
* `make -C test verify-lang LANG_DIR=<dir>` checks every catalog compiled from a directory of `.lang` files against its
  source, and `make -C test translator_tsan` runs the translator test under ThreadSanitizer.

## [3.00] - October 25, 2026

### Added

**Popovers (`GuiPopover.h`)**
* `GuiPopover`: a panel that opens beside the control that asked, over the screen it came from, with a tail that
  points at the control. A full-screen overlay: derive from it, say where it opens in the constructor
  (`GuiPopover(Anchor(button), Insets(top, bottom, side))`), build the panel in `ui`, and hand it to `setPanel()`,
  which sizes it from the card, places it and attaches `ui`. It is dismissed by B, a click from any controller whose
  pointer is off the panel (each controller decides for itself), or `dismiss()`; the screen watches `isDismissed()` /
  `dismissedBy()` and can `reopen()`. It does not run itself, so the caller shows it on top of the screen it came
  from and disables that screen while it is open.
* One class holds everything: `GuiPopover::Anchor` (a rectangle, or `Anchor(control)` from a control's own geometry),
  `Insets`, `Position`, `Tail`, `TAIL`. The placement arithmetic is static (`GuiPopover::place()`, `tailAt()`,
  `maxHeight()`), needs no popover and is tested on the host. Below the anchor when it fits, else above, else in the
  band between the bars; a popover whose anchor is in a bar comes straight out of it; never outside the side margins.
  `maxPanelHeight()` gives the band for the popover's own screen and insets, to size a panel before building it.
* The Layout demo's Scheme button opens a `GuiSchemePopover`, the sample of how to use it.
* Host tests: `popover_test` (placement, including a sweep over many anchors and sizes; built with the element tests) and popover behaviour in
  `ui_test` (placement on screen, B, click away, click on the panel, two pointers, disabled). The host stubs can now
  report presses per controller (`g_perController`, `g_primaryMask`, `g_secondaryMask`) and build an `InputController`.

**Shape geometry (`GuiGeometry.h`)**
* `GuiMesh` tessellates rectangles, rounded rectangles (per-corner
  radii, capsules), ellipses, convex polygons, lines, outlines (inside /
  centre / outside), arc strokes and soft shadows into triangle lists of
  `MeshVertex` (position plus per-vertex RGBA). `GuiFill` gives a solid
  color or a two-color linear gradient. Edges are anti-aliased by a
  feathered fringe that fades to alpha 0, so no multisampling is needed.
  Platform-agnostic: no GX, GX2 or FreeType dependency.
* `GuiPath` (lines and cubic Beziers) and `GuiFlattenPath()` /
  `GuiPathBounds()`: flatten to a polygon within a tolerance
* `GuiMesh::addPolygon()` fills concave polygons (ear clipping). Strokes 
  don't fold over a corner next to a very short edge, and every triangle of 
  a band or fill is wound the same way.
* `PixelColor` moved from `VideoDriver.h` to the new `drivers/Mesh.h`
  (still included by `VideoDriver.h`) next to the new `MeshVertex`, so
  host builds can use them without FreeType.
* Host-side tests in `test/` (`make -C test`): coverage, winding,
  gradient, feather and degenerate-input checks, plus a software-rendered
  PNG gallery. Run by CI.

**Mesh drawing (`ImageRenderer::drawMesh`)**
* New pure virtual `ImageRenderer::drawMesh(const MeshVertex*, size_t)`
  draws a triangle list with per-vertex colors in design-canvas
  coordinates, blended source-over, so gradients and feathered edges
  cost one draw. GameCube/Wii: a `GX_TRIANGLES` loop (split at 65535
  vertices) in the same GX state as `drawRectangle()`. Wii U: a new
  `WutDrawCmd::Kind::Mesh` backed by a per-frame vertex arena
  (`2^18` vertices), drawn through `ColorShader` with identity
  uniforms; no new shader. A mesh that does not fit in what is left of
  the arena in a frame is dropped.
* Demo: a **Shapes** page (Settings > Shapes) draws the gallery from
  `GuiMesh` with no image assets.

**Shape mesh cache and backend-resident meshes**
* New `GuiMeshCache` (`GuiMeshCache.h`): shapes with the same size,
  corners, paint, feather and curve tolerance share one cached mesh
  instead of each tessellating and holding its own (a keyboard's letter
  keys use one). Unreferenced meshes stay cached up to a budget (32768
  vertices, longest idle evicted first); `GuiMeshCache::flush()` frees
  them, and the demo calls it when the menu exits.
* `GuiShape` fades between states in four steps whose in-between meshes
  are shared and cached, instead of re-tessellating every frame of a fade.
* New `ImageRenderer::createMesh()` / `destroyMesh()` /
  `drawMeshInstance()` (default no-ops, so `drawMesh()` remains the
  fallback). A mesh drawn a second time is handed to the backend:
  GameCube/Wii record it as a GX display list placed with the position
  matrix (`GX_CallDispList`); Wii U keeps static GX2 vertex buffers placed
  with `ColorShader`'s offset and scale (`WutDrawCmd::Kind::MeshInstance`).
  Destroyed meshes are freed only once the GPU is done with them (after
  `GX_DrawDone()` / after draining GX2 in `prepareFrame()`). Draws with
  alpha below 255 still go through `drawMesh()`.
* Smaller meshes: the default curve tolerance of `GuiMesh` is 0.3 (was
  0.15), `GuiShape` uses 0.3 physical pixels, shadow bands scale with the
  blur (2 to 6, was always 6), and a fill's anti-aliased edge is left out
  where an opaque inside outline covers it (`edgeFringe` on
  `addRoundRect()` / `addEllipse()` / `addRect()` / `addPolygon()`).
  A resting 40x40 key goes from 2664 to 1332 vertices.

**Code-drawn widgets: paints, themes, shapes**
* `GuiPaint` describes a look (fill or gradient, outline, shadow or
  glow) as a chainable value: `GuiPaint().gradient(a, b).stroke(2, edge).shadow(14, black, 0, 4)`.
  Paints compare and blend (`GuiPaint::mix`), and a part that exists on one
  side only fades in or out. `GuiShapeStyle` is a set of paints per state
  (normal, focused, pressed, disabled); unset states fall back sensibly.
* `GuiTheme` holds the shared colors and metrics and builds ready styles:
  `panelStyle()`, `cardStyle()`, `buttonStyle()`, `chipStyle()`.
  `GuiTheme::current()` is the library-wide theme.
* `GuiShape` is a `GuiElement` that draws a rectangle (optionally rounded,
  or a capsule) or ellipse from a `GuiShapeStyle`, scaled and faded like an
  image, with blended changes between states. Geometry is cached and only
  rebuilt when size, style or feather change.
* `GuiButton` image and icon slots now take any `GuiElement` (a `GuiImage`
  still works unchanged), and the button mirrors its state into them
  (`setState` / `resetState` are now overridden), so a `GuiShape` inside a
  button restyles itself on hover, press and disable.
* Demo: the Shapes page gains two image-free buttons, one live and one
  disabled, with centred labels.

**Layout containers**
* `GuiRow`, `GuiColumn`, `GuiGrid` and `GuiOverlay` are `GuiWindow`s that
  place and size their children from rules: padding, spacing, justify
  (start, centre, end, space-between), alignment across the main axis
  (including stretch), and growth weights. `GuiItem` carries per-child
  options: `row.add(&label, GuiItem().grow(1))`. `addSpace()` and `addGap()`
  add flexible and fixed empty space. A container width or height of 0 fits
  the content. `GuiOverlay` stacks children in one box; a `background()` child
  fills it, which is how a shape goes behind content.
* Layout runs by itself: when a child's size or visibility changes, or the
  container's rules change, it reflows (a label with new text pushes its
  neighbours), and nested containers settle in one pass. The math lives in
  the platform-agnostic `GuiLayoutSolver` and is tested on the host.
* `GuiElement` gains a small layout protocol (`getNaturalSize`,
  `setLayoutPosition`, `setLayoutSize`, `layout`, `collectNavigable`) with
  defaults that suit any sized element. `GuiText` reports its rendered size;
  layout places text with `setAlignment(LEFT, TOP)`, which is what anchors it
  by its top-left corner.
* `GuiWindow` moves the D-pad selection through nested layout containers by
  on-screen position (`GuiNavigate`): the nearest selectable item in the
  direction, rows of mixed heights count as one row, and moving sideways past
  the end of a row continues on the next. Disabled buttons are skipped. A window
  without layout containers keeps the existing selection behaviour.
* Demo: a **Layout** page builds the Controllers screen from the design
  mockups with the containers: a title bar, two cards, a grid of facts and a grid of
  buttons that the D-pad moves between in every direction.

**Builder layer (`GuiUi.h`)**
* `UiScope` creates and owns a page's elements (`make<T>()`, or `row()`,
  `column()`, `grid(n)`, `overlay()`, `label()`, `chip()`, `button()`, `card()`), so building a
  screen needs no `new`, no `delete` and no helper structs holding the pieces. Teardown is safe in
  any parent/child order (elements made by a scope unhook themselves). `own<T>()` keeps any
  other object for the scope's lifetime. The scope also holds the defaults the widgets use: the
  click trigger, the sounds and the theme.
* Bindings: `label.bind([&](UiText& t){ t.format("battery %d%%", pct); })` keeps text equal to a
  function's result, `visibleWhen()` and `enabledWhen()` do the same for visibility and enabled
  state, and `ui.bind(fn)` runs anything once per frame. They run when the scope is attached to
  a window (`ui.attachTo(window)`); the text is only rebuilt when the string changes.
* `GuiLabel`, `GuiChip` and `GuiTextButton` draw from `GuiTheme` with no image assets.
  `GuiTextButton` is a capsule that lights up on focus, with a centred label, `onClick` and
  `onFocus` callbacks, and a button with a callback stays selected after a click so the
  D-pad keeps its place; without a callback `getState() == STATE::CLICKED` still works as before.
* `GuiCard` is a container with a styled backdrop that the D-pad and pointer can select and
  click: focus glow, `onFocus`, `onClick`, `disabled()` / `enabledWhen()` (it disables its
  surface, never the window, which would dim the screen) and `selectable(false)` for a plain panel.
* `GuiLayout` gains `add(GuiElement&)` and short setter names (`size`, `gap`, `pad`, `align`,
  `justifyContent`) so a layout reads top to bottom. `GuiFormat()` is `printf` returning a
  `std::string`.
* The Layout demo is rewritten with the builders: the whole Controllers screen is one
  constructor, with focusable cards, live battery figures, a status line driven by callbacks and
  a button that enables itself once a card has been visited.
* Host tests: a `host_stubs.cpp` stands in for the platform pieces so the real containers,
  builders and window run on a host, and `test_ui` runs under AddressSanitizer and UBSan
  (builder teardown order, bindings, callbacks, card selection and the whole demo screen's D-pad
  traversal). `make -C test all elements` runs everything; CI does.

**Theming**
* The controller drawing and the list and bar styles don't bake in a palette: the silhouette, stick wells and
  aps, the focused-row bar, the dark bar and the focused-button outline are derived from the `GuiTheme` colors
  (`GuiMixColor()`, a new public per-channel blend), so an app theme recolors them.
* Selection skips hidden elements (`visibleWhen(false)`), so a panel that is not showing cannot take the D-pad.

**Builders**
* `GuiTextButton::fontSize()` sets the label's size, for compact buttons such as key caps.

**Demo controller drawing and the configuration screen**
* The controller drawing is demo code, not part of the library core: `controllerlayout` describes a
  controller as data (a silhouette of rounded pieces and a table of controls keyed by the `INPUT_BTN_*` /
  `INPUT_TRIGGER_*` / `INPUT_THUMB_*` bits; `ProControllerLayout()` is a Pro-style pad), `controllerdraw` holds
  the platform-agnostic, host-tested geometry, and `controllerview` is the element that draws any layout, lights
  controls up while pressed (`setLit`), highlights the control being edited (`setHighlight`), leads a line from
  a list row to it (`setLeader`) and moves analog sticks (`setStick`). Create it with
  `ui.make<ControllerView>(layout, scale)`. libgui itself only provides the building blocks they are made from.
* `GuiGlyph` is a small control icon drawn from shapes (a lettered circle, a bumper, D-pad arrows, plus, minus,
  stick click, capture, home) for list rows and hint bars; `ui.glyph(GLYPH::BUTTON, "A")`.
* `GuiRoundRectPolygon()` returns a rounded rectangle as a polygon, rotated about its center, so a shape
  can be tilted or several pieces merged into one silhouette (draw each piece's outline first and the fills after).
* `GuiTheme::rowStyle()` (a flat list row that shows a gray bar when focused) and `barStyle()`.
* Demo: a **Controller** page (Layout > Config) is a controller configuration screen: the controller in
  the middle, shoulder and system controls in lists on either side, the sticks, D-pad and face buttons grouped
  underneath, and a highlight and leader line that follow the selected row. Every row is a `GuiCard`, so the
  D-pad and pointer move between them; A on a row picks the next example target.

* `SHAPE::TRIANGLE_UP/DOWN/LEFT/RIGHT`: a filled triangle in the rectangle, apex on the middle of one side (fill only:
  no outline, shadow or corner radii), and `GuiShape::setArrow(dir, rest, lit)` for a small arrow that lights while
  its button is highlighted (scroll arrows, the tail of a popover).
* `GuiTheme::highlight` (the selected row or list item), `mark` (what is being edited or pointed at) and `shadow`
  (the card's drop shadow). The defaults leave the look as it was (`highlight` starts as the mix of `surfaceRaised`
  and `outlineStrong` that the focused row used); a theme that changes those colors sets `highlight` as well.
* `GuiCard::select()`, `deselect()` and `isSelected()`; `GuiTextButton::litTextColor()` for a light highlight.

**Pictures on code-drawn buttons (`GuiImageData::loadClipped()`)**
* `loadClipped()` loads a picture centred in a box with rounded corners (moved by an offset, optionally inset):
  whatever falls outside the box or the corners is cropped and the mask edge is anti-aliased, so a picture on a
  code-drawn button cannot spill over its border. The object takes the box size. It stages the picture in the same
  scratch buffer as every other decode and reuses its texture the way `reload()` does. Nothing about `decodeImage()`
  changed.
* Host tests for `GuiImageData` (`make -C test elements`): PNGs built in memory against a fake renderer, covering
  colour types, resizing, texture reuse, a caller-supplied or borrowed texture, failure cases and `loadClipped()`.


### Changed

**Core and widgets are separate (`source/widgets/`)**
* `GuiFileBrowser`, `GuiOptionBrowser` and `GuiKeyboard` moved from `source/libgui/` to the new `source/widgets/`.
  They are built from the core but may depend on application data and assets, so they belong to the application.
  `widgets/GuiWidgets.h` includes them; `libgui/Gui.h` no longer does. Add `source/widgets` to `SOURCES` and
  `#include "widgets/GuiWidgets.h"` where a widget is used.
* `libgui/Gui.h` no longer includes the application's `filelist.h`. Nothing in the core uses an asset, so the host tests
  no longer generate asset stubs. A file that uses bin2o'd assets includes `filelist.h` itself.
* Every widget `.cpp` includes its own header, and widget headers include `libgui/Gui.h`, so each can be included on its own.

**The core has no built-in look (`GuiThemeInit()`)**
* `GuiTheme` no longer carries default colors or numbers. The application defines `void GuiThemeInit(GuiTheme&)` (the
  template's is `source/theme.cpp`, with the values the library used to hard-code); `GuiTheme::current()` fills the
  theme from it on first use. A program that does not define it fails to link, and `GuiTheme t;` is all zero.
  `GuiTheme.cpp` contains no style literals. See `doc/theming.md`.
* New theme fields replace numbers that were hard-coded in the core: `glyphSize`, `glyphBumperWidth`,
  `glyphBumperHeight`, `glyphFontSize` and `glyphFontSizeSmall` (`GuiGlyph` sizes and letter sizes), and the recipe
  tuning `shadowOffsetY`, `glowGrow`, `focusGlowAlpha`, `pressGlowAlpha`, `buttonGlowBlur`, `buttonGlowAlpha`,
  `rowPressAlpha`, `cardDisabledAlpha`, `buttonDisabledAlpha`, `buttonStrokeLight` and `barDarken`. The template's values
  reproduce the previous look exactly.
* `textInverse` is the ink on a glyph badge (the badge is filled with `text`); `GuiGlyph` used `textOnAccent` for the
  letter and for the symbol, which only worked because the two happened to contrast the same way.
* `highlight` no longer has a computed default (it was a mix of `surfaceRaised` and `outlineStrong`); set it in
  `GuiThemeInit()`.
* Host tests link `source/theme.cpp`; new checks cover the zero theme, the tuning fields and glyph sizes and ink.


## [2.01] - October 1, 2026

### Added

**Wii U high-resolution assets**
* A second, higher-resolution asset set for Wii U (`data/images_hd`,
  selected by `Makefile.wiiu`), replacing the shared 480p
  `data/images` set used by GameCube/Wii on that platform.
* `PlatformConfig`, passed to the now-parameterized `Platform::init()`
  (previously `init(int width, int height)`): carries the design canvas
  size plus `assetScaleX`/`assetScaleY`, the ratio between a
  higher-resolution asset set and the design canvas. `GuiImageData`
  divides a decoded image's pixel dimensions by these factors so layout
  code keeps working in the one shared 640x480 coordinate space.
  `Platform::getConfig()` returns the config a platform was initialized
  with.

### Changed

**Wii U rendering performance**
* `WutVideoDriver` now records every UI draw into a list, and
  replays it once against the TV context and once against the GamePad
  context per frame, instead of switching GX2 contexts on every single
  draw. Consecutive draws that share a shader, quad attributes, texture,
  or sampler skip re-binding them on replay.
* `ImageRenderer::destroyTexture()`/`GlyphRenderer::destroyTexture()` on
  Wii U now flush the pending draw queue first, so a texture is never
  freed while a still-unreplayed draw references it.

**Text scrolling**
* `GuiText`'s horizontal scroll now advances by comparing the video
  driver's frame timer to the tick of its last step
  (`GuiText::scrollStepDue()`), rather than checking
  `frameTimer % textScrollDelay == 0`.

**Wii U input**
* Wii U Pro controllers and Bloopair both now work
* Wiimote pitch/roll/yaw (`hw_pitch`/`hw_roll`/`hw_yaw` for
  `INPUT_HW_DRC`) are now reported in degrees rather than raw
  `vpadStatus.angle` units.
* The Wiimote IR pointer's `cursor_angle` is now computed from
  `atan2(angle.y, angle.x)` instead of being set directly from
  `kpadStatus.angle.y`, fixing incorrect on-screen cursor rotation.
* Sideways-Wiimote detection with no extension connected now follows
  `setWiimoteOrientation()`/`getWiimoteOrientation()` instead of
  guessing from raw accelerometer axis magnitude.

**Logging**
* Wii's UDP log backend (`OgcLoggerUdp`) now waits for the network to
  actually be up (`WiiNetwork::notifyWhenUp()`) instead of calling
  `net_init()` synchronously from `init()`, and fixes the
  `sockaddr_in`/`net_sendto()` length (`sin_len`) libogc2's `net_*` BSD
  socket shim expects but doesn't enforce.
* GameCube/Wii's USB Gecko log backend (`OgcLoggerUsbGecko`) now uses
  libogc's `<ogc/usbgecko.h>` instead of a hand-rolled EXI identify/send
  protocol.
* Log lines can be prefixed with a `[seconds.milliseconds]` timestamp
  since process start (`LogConfig::includeTimestamp`, on by default).

### Fixed

* Wii U (`WutFileSystemDriver`): browsing into a mounted SMB share used
  its non-stable `prefix` for path construction instead of
  `stablePrefix`, breaking directory listing under some mount orders.

## [2.00] - September 23, 2026

The headline of this release is **Wii U support**, added alongside a
**GameCube build** - both made possible by refactoring the library
behind a real hardware abstraction layer. libgui went from "a Wii
library" to "a library that happens to run on three consoles" without
changing the public shape of `GuiElement`/`GuiWindow`/`GuiButton`/etc.
Existing Wii apps built against 1.07 will need to update against the new
driver layer (see below) but the core widget API is unchanged.

This release also adds full storage hot-plug with multiple simultaneous
USB drives, network shares (SMB) on every console, and a multi-backend
logging framework.

### Added

**Wii U support**
* New `WutPlatform`, and a full `drivers/wut/` driver set: `WutVideoDriver`
  (GX2 + libwhb's `WHBGfx*` helpers, submitting the same UI to the TV and
  GamePad every frame), `WutAudioDriver` (AX/sndcore2, 16 fixed voice
  slots plus a ring-buffered stereo stream path, mixed to both the TV and
  the GamePad), `WutInputDriver` (VPAD for the GamePad's stick/buttons/
  touch, KPAD/WPAD for up to 4 Wiimotes/Nunchuks/Classic/Pro
  Controllers), `WutFileSystemDriver` (see **Storage** below), and
  `WutThreadDriver` (coreinit `OSThread`/`OSMutex`/`OSCondition`).
* Two small custom GX2 shaders (`Texture2DShader`, `ColorShader`) plus
  the supporting shader plumbing (`Shader`, `VertexShader`, `PixelShader`,
  `FetchShader`) in `drivers/wut/shaders/`, replacing GX's fixed-function
  pipeline for the Wii U build.
* GamePad touch input mapped onto the same unified cursor/button fields
  used by the Wiimote's IR pointer, so touch-driven UI works without a
  separate gesture API.
* HOME button handling: HOME is delivered to the app as an ordinary
  `INPUT_BTN_HOME` press rather than opening the system overlay, and
  `WutInputDriver::openHomeButtonOverlay()` opens the overlay on demand.
* `Makefile.wiiu`, packaging the `.rpx` into a `.wuhb` via `wuhbtool`
  with icon/TV-splash/GamePad-splash assets under `meta/`.

**GameCube support**
* New `GameCubePlatform` and `GameCubeFileSystemDriver` (SD Gecko in
  memory card slot A or B, SD2SP2 in serial port 2, GC Loader, and DVD),
  plus `Makefile.gc`. Video/audio/input code is shared with the Wii build
  and selects GameCube behavior at compile time via devkitPPC's `HW_DOL`
  macro.

**Hardware abstraction layer**
* Introduced the `Platform` composition root and the abstract driver
  interfaces (`VideoDriver`, `AudioDriver`, `InputDriver`,
  `FileSystemDriver`, `ThreadDriver`, and the `Logger`'s `LoggingDriver`
  backends) that `source/libgui/` now talks to exclusively - no platform
  header is included outside `source/drivers/`.
* `InputPadData`/`InputController`: a platform-agnostic per-channel
  input snapshot and a persistent per-channel controller object that
  owns orientation, deadzone, and directional-repeat/scroll-delay logic,
  replacing driver-specific pad handling in app code.
* Application lifecycle on `Platform`: `Status` (`Running`, `Paused`,
  `Exiting`), `SystemEvent` (`ShutdownRequested`, `ResetRequested`),
  `triggerExit()`, `shouldExit()`, and `requestExit()`, which shuts the
  drivers down and ends the app the way each console expects (return to
  the Wii U system menu, IOS power-off on Wii when the power button
  started the exit, plain exit otherwise). On Wii U the status is
  `Paused` while the app is in the background, and the video and audio
  drivers skip their work.
* `VideoDriver::getRefreshRate()`/`getDeltaTime()`

**Storage**
* Storage device enumeration/mount/poll unified behind `FileSystemDriver`
  (`StorageDevice`, `MountResult`), with a device-checking thread and
  hot-plug polling designed to run independently of the main loop.
* Full hot-plug on all three consoles. Wii: SD, USB, and DVD presence is
  polled. GameCube: SD Gecko slots A/B and SD2SP2 are polled with an EXI
  presence probe. Wii U: SD is static, USB attach/detach is detected by
  scanning the USB stack for storage interfaces (`WutUsbProbe`), and a
  mounted USB volume is verified with a real uncached sector read so a
  pulled drive is noticed even when the filesystem cache could still
  answer.
* Multiple simultaneous USB drives: up to three on Wii (`WiiUsbMulti`
  opens each IOS mass-storage device independently and exposes each as its
  own disc interface) and up to three on Wii U, as `DEVICE_USB`,
  `DEVICE_USB2`, and `DEVICE_USB3`. Drives take the first free slot in
  attach order.
* Wii U USB storage through libmocha's raw disc interface and libdvm
  (`dvm_wut`), which mounts FAT, exFAT, and NTFS volumes. The SD card is
  mounted natively by Cafe OS.
* `StorageDevice` carries a volume label, an `alwaysListed` flag, and
  optional capacity/free-space/block-size/read-only telemetry
  (`metricsValid`; filled in by the Wii U driver). `isDevicePresent()` is
  a cheap cached presence check that never mounts anything, so a device
  list can show only devices that are actually there.
* `getValidLoadDevices()`/`getValidSaveDevices()`, `getPath()` helpers, and
  `FindFirstMountedPath()`.

**Network shares (SMB)**
* New `SmbDriver` interface, owned by `FileSystemDriver` and reached via
  `getSmb()`, with `OgcSmbDriver` (GameCube via the Broadband Adapter, and
  Wii) and `WutSmbDriver` (Wii U), all built on libsmb2. A connected share
  is mounted as the `DEVICE_SMB` device at `smb:/` through a newlib
  devoptab, so the app uses ordinary POSIX file calls. `connect()` brings
  the network up as needed and returns `Success`, `InvalidSettings`,
  `NetworkUnavailable`, or `ConnectFailed`, with libsmb2's own error text
  available from `getLastError()`.

**Logging framework**
* New multi-backend `Logger` (`Logger.h`), reached through the
  `LOG_DEBUG`/`LOG_INFO`/`LOG_WARN`/`LOG_ERROR` macros (also usable from C
  code), with four severity levels plus `None`.
* Backends behind a `LoggingDriver` interface: console debug output
  (`SYS_Report`/`OSReport`), non-blocking UDP (Wii and Wii U), USB Gecko
  over EXI (GameCube and Wii), USB serial (Wii U, when the optional
  `usbserial` module header is available at build time), and a generic
  stdio-based file backend (`LoggerFile`) that works on every platform.
* `LogConfig` selects a single backend or, with `LogMode::Multi`, any
  combination via a `LOGGER_*` bitmask; configures the UDP target, Gecko
  channel, serial baud rate, log file path and flush policy
  (`Immediate`, `EveryNWrites`, `Never`); and toggles level tags and
  sequence numbers. The console debug output can be mirrored
  automatically, so logging works in emulators with no configuration.
* Reconfigurable at runtime: `Logger::init()` can be called again and
  reconciles the active backends, and `setLevel()` changes the minimum
  severity. A backend that fails to start (no SD card, bad address, no
  network) is skipped and reported instead of being fatal.
* Allocation-free (fixed 512-byte stack line buffer), thread-safe (one
  mutex serializes dispatch), and harmless to call before the logger
  exists or after it shuts down. Custom backends can be added with
  `registerBackend()`.
* Compiled out entirely by default: with `LOGGING_ENABLED` at 0 every
  `LOG_*()` call expands to nothing, so no format strings or argument
  evaluation are left in the binary and the logger is never created. Build
  with `-DLOGGING_ENABLED=1` to enable it.

**Threading and timing**
* `Thread`/`Mutex`/`Cond` RAII wrapper classes, backed by `ThreadDriver`,
  plus a portable `ThreadPriority` enum, `MutexLock` scope guard,
  `ThreadSync` (a mutex with a work and an idle condition variable), and
  `ThreadId` for comparing threads, including the main thread.
* Cooperative thread stopping: `Thread::requestStop()`/`stopRequested()`
  and an optional wake callback passed to `start()` to break a thread out of
  a wait.
* `Thread::JoinAll()`, an app-exit safety net that stops and joins every
  thread still running, so nothing touches driver state once shutdown
  begins.
* Platform-agnostic `SystemTime`/`Ticks` monotonic timing helper
  (`Time.h`) so app and library code no longer calls `gettime()`/`LWP_*` or
  their Wii U equivalents directly.

**Input**
* Adaptive IR pointer smoothing on Wii U using a One Euro Filter
  (`OneEuroFilter.h`): heavy smoothing at rest, light smoothing during fast
  motion.
* Menu hover rumble is a short tick with an enforced quiet gap, so moving
  across buttons doesn't buzz continuously. The Wii U GamePad uses a
  reduced-amplitude rumble pattern. `InputDriver::setRumbleEnabled()` toggles
  rumble globally.
* `InputDriver::setWiimoteOrientation()` selects vertical or horizontal
  Wiimote orientation for the Accept/Cancel triggers and directional input.

**Audio**
* `GuiSound` separates volume into music (any looping sound) and sound
  effects (any non-looping sound), each with its own global default volume.

**Rendering & assets**
* Rewritten, platform-agnostic FreeType2-based text renderer
  (`GuiTextRenderer`) with per-pixel-size glyph shaping/caching,
  delegating only the final rasterized-quad draw to a `GlyphRenderer`.
* New hashed msgid → UTF-8 `GuiTextTranslator`, loading a single binary
  `.lang` blob instead of per-string lookups.
* New built-in Tremor (integer OGG) player (`GuiSoundOggPlayer`),
  shared by every platform's `AudioDriver` for the background stream.

**Template app**
* Network Share settings screen (connect/disconnect and status), device
  list with volume labels that shows only devices that are present, error
  prompts when a device or share can't be opened, a "Wii U Overlay" button
  on Wii U, and orderly shutdown of the device-checking thread.

### Changed
* `GuiImage`/`GuiImageData` refactored to use significantly less memory:
  PNG decoding moved out of the video driver and into `GuiImageData`
  itself, using a single caller-supplied decode scratch buffer
  (`GuiImageData::setDecodeScratch()`) shared across every decode instead
  of a fresh allocation per image; decoding now fails fast if no scratch
  buffer has been set.
* Types standardized on `<cstdint>` fixed-width types throughout the
  public API.
* Binary/media assets moved out of `source/` and into `data/`.
* Numerous internal renames for consistency now that the same classes
  serve three platforms instead of one.

### Fixed
* GUI selection/focus edge cases, and proper cleanup when elements are
  removed from the main window mid-frame.
* Quirks in `GuiFileBrowser`/`GuiOptionBrowser` paging.

### Documentation
* Doxygen coverage extended to the entire `source/drivers/` hierarchy
  (previously only `source/libgui/` was documented), covering the
  abstract interfaces and both the `ogc` and `wut` concrete driver sets.
* Filled in missing/incorrect class and method documentation across
  `source/libgui/` (`GuiSoundOggPlayer`, `GuiTextRenderer`,
  `GuiTextTranslator`, `GuiTrigger`, and others).


## [1.07] - June 28, 2026
* Bugfix for virtual keyboard space key (missing null termination) (retro100)
* Updated build config for newer bin2o/devkitPPC header generation (Spotlight)
* Added WiiU Controller (libwiidrc) input support, split headers and began C++11 conversion, fixed optionbrowser/demo issues and truncation/unused-parameter warnings (Carsten Teibes)
* Added README.md (bladeoner)
* Fixed FreeType/portlibs linking order (meta)
* Fixed on-screen keyboard issues, bumped GUI thread memory, removed custom FreeType dependency, compressed images and fixed sRGB profile, updated makefile for current devkitPPC, silenced a compiler warning (dborth)

## [1.06] - July 22, 2011
* Compatibility with devkitPPC r24 and libogc 1.8.7
* Minor bug fixes and optimizations

## [1.05] - October 16, 2009
* Text alignment corrections
* Compatibility with devkitPPC r18 and libogc 1.8.0
* Removed outside dependencies - uses only devkitpro portlibs now
* Added grayscale method to image class (thanks dimok!)
* Other minor optimizations

## [1.04] - August 4, 2009
* Rewritten ogg player - fixed a crashing bug
* Improved text rendering performance
* Improved logic for option browser and file browser classes
* Onscreen keyboard class improvements
* GuiText: Added SetScroll and SetWrap and changed behavior of SetMaxWidth
* Other minor GUI logic corrections and code cleanup

## [1.03] - May 22, 2009
* Add file browser class to template - browses your SD card
* New images for the template (thanks mvit!)
* Add a function to get the parent element

## [1.02] - April 13, 2009
* Fixed letterboxing on PAL
* Add STATE_HELD for held button actions (eg: draggable elements)
* Now tracks state changes per-remote
* Default constructor for GuiImage
* Keyboard corrections, added more keyboard keys
* Better handling of multiple wiimote cursors on-screen
* Added functions for the ability to alter button behavior for all states
* Documented GuiTrigger class
* Refactor - moved trigger class definition to gui.h

## [1.01] - April 5, 2009
* Changed default sound format to 16bit PCM 48000
* Added loop option for OGG sound playback

## [1.00] - April 4, 2009
* Initial release
