# Input

Every driver's `update()` builds one platform-independent `InputPadData` per
channel per frame: a unified button bitmask (pressed / held / released) that
is a superset of every supported controller, plus per-hardware-profile copies
(GameCube pad, Wiimote, Nunchuk, Classic Controller, Wii U Pro Controller,
Wii U GamePad, Switch Pro Controller, Switch Joy-Con pair, a single left
or right Joy-Con, SDL gamepad, and keyboard and mouse) so a controller made of several parts - for example a Wiimote
with a Nunchuk - reports each part separately before they are merged. It also
carries the pointer position and angle, whether the pointer is valid, whether
it came from touch, and the raw touch point. A persistent `InputController` per channel turns
that into what widgets consume: analog stick to direction conversion,
accelerating directional repeat, the optional stick pointer, and Wiimote orientation,
so none of that logic is duplicated per platform.

* **Stick as direction.** The left stick steps through widgets like the D-pad. A
  direction engages when the stick passes 39% of its travel and releases below 20%, and once
  one is held the other axis must lead by 25% to take over, so a wobbling stick does not flip
  between directions. A fresh push fires at once, like a D-pad press.
* **Repeat.** A held direction repeats after an initial delay and then speeds up the
  longer it is held. The D-pad and buttons wait 0.2 s, then repeat every 0.08 s, falling to
  0.012 s after one second of holding. The stick uses a gentler curve, since it is harder to
  release precisely: 0.3 s, then 0.12 s falling to 0.04 s over 1.5 seconds. `InputController::up()`,
  `down()`, `left()` and `right()` return true on the press and on each repeat.
* **Stick as pointer.** `SetStickPointerEnabled(true)` (or `InputController::setStickPointer()`
  for one channel) makes the left stick move the pointer like a mouse instead of stepping
  through widgets; the D-pad still steps, and a D-pad press puts the pointer away at once. Speed grows with the square of the
  deflection past a 15% deadzone, up to 480 canvas pixels per second. A pointer
  that something else is already showing (IR, touch) is taken over from where it
  is, and handed back when the stick is released; otherwise the stick's pointer
  stays for 3 seconds and then goes away so the D-pad selection shows. It is off by
  default: a game reads the same pad state and must not see a stick-driven cursor, so
  an application turns it on for its menus and off for the game.

* **Pointer smoothing.** The Wii U driver filters the Wiimote IR pointer with
  a One Euro Filter (`OneEuroFilter.h`), which smooths heavily while the
  pointer is nearly still and backs off as it moves faster - a steady cursor
  at rest without lag on fast sweeps.
* **Touch.** The Wii U GamePad, the Switch touch screen, and a Linux touch screen are reported the same way. A driver reports the first
  finger down (the primary finger; a second finger is ignored until every finger is up, so it can never take over a
  touch) as a `TouchPoint` in `InputPadData::touch[0]`: where it is, in design-canvas pixels, and its phase (`Began`,
  `Moved`, `Stationary`, `Ended`, `Cancelled`). `TouchMapToCanvas()` and `TouchTracker` (`InputTouch.h`) do the scaling
  and the following of the finger, so a driver only supplies the contacts its panel reports. `touchHw` names the
  screen's hardware profile (`INPUT_HW_DRC` on Wii U), which is how haptics find the right device. Touch belongs to
  channel 0 and is never put into a hardware profile, so a game cannot map it.
* **Taps and drags.** The `InputController` runs the finger through a `TouchRecognizer` (`TouchGesture.h`), which
  tells a tap (the finger lifts without having moved past the slop, 12 canvas pixels) from a drag (it did), and
  gives widgets the result as `controller->touch()`: one-frame edges (`began`, `tapped`, `dragBegan`, `dragEnded`,
  `ended`), the position, the movement since last frame and since touch-down, and the velocity over the last tenth of
  a second (the release velocity on the frame a drag ends). `touchTuning()` holds the thresholds. The recognizer
  reads no hardware and includes no platform header, so it is tested on a PC.
* **What a widget that only knows a pointer sees.** Existing widgets need no change for touch. While the finger is
  down and has not decided, the pointer is valid at the finger, so the widget under it shows its hover look. A tap
  presses A when the finger lifts (and holds it that frame, and releases it on the next; a sideways Wiimote's 2
  goes with it), with the pointer at the lift position for the first of the two only: a click happens on release,
  never on touch-down, so the start of a swipe cannot click, and a screen that the click opens never sees the
  finger. Once the finger drags, the pointer is hidden from everything (`validPointer` is false), so nothing under it
  hovers, rumbles or clicks; `touch().pointerLost` is true on the frame a drag or a lost contact takes the pointer
  away, which `GuiButton` uses to let go of a touch hover. It is not set after a tap, so a new screen keeps its
  preselected element.
* **Claiming a drag.** A widget that scrolls or spins by dragging asks for the drag in progress with
  `controller->claimDrag(this, horizontal, vertical)`. The first to ask wins, and only if the drag runs along an
  axis it takes (a sideways swipe is not a vertical list's); the owner keeps it through the frame the touch ends,
  so it can fling. `controller->swallowTap()` marks the touch in progress as already used (a finger put down to
  stop a coasting list, say), so that when it lifts it is not a tap.
* **Scrolling a list.** `GuiScrollTouch` (with the arithmetic in `GuiScroll.h`) is the one implementation of touch
  scrolling for a list of rows with a scrollbar. The widget keeps its rows and scrollbar and tells it where they are
  each frame (`GuiScrollMetrics`); it answers with the first row to show. A drag in the list moves the rows with the
  finger, a whole row at a time; letting go in motion sets them coasting to a stop (or to either end); a finger put
  down on a coasting list stops it and is not a tap; and a finger anywhere along the scrollbar holds its thumb from
  touch-down, with the thumb under the finger. Only channel 0 is looked at.
* **HOME button.** On Wii U the HOME button is delivered to the app as an
  ordinary `INPUT_BTN_HOME` press, and the system HOME menu overlay doesn't
  open on its own, so the app decides what HOME does.
  `WutInputDriver::openHomeButtonOverlay()` opens the overlay on demand (the
  demo's "Wii U Overlay" button). On Switch the system keeps HOME for itself
  and it never reaches the app, so an app that needs a way into its own menu
  has to offer one on another button. On Linux, F1 and a gamepad's Guide
  button (where the system lets the app have it) report `INPUT_BTN_HOME`.
* **Linux controllers.** `SdlInputDriver` reads up to four SDL gamepads in SDL's
  standard layout (`INPUT_HW_GAMEPAD`; south is A), plus the keyboard and mouse
  (`INPUT_HW_KEYBOARD`) on channel 0. The mouse is a pointer from its first
  movement until the next gamepad or key press.
* **Switch controllers.** `NxInputDriver` reads up to four players, and
  player 1 also takes the console's own controls in handheld mode. A pad is
  reported as the profile that matches what is connected to it: a Pro
  Controller, a Joy-Con pair (detached, or attached in handheld mode), or a
  single Joy-Con. A single Joy-Con is held sideways, and its buttons are
  named by where they are then: the one nearest the right is A, bottom B,
  top X and left Y, its SL and SR rail buttons are L and R, and its stick is
  turned with the controller. This replaces Wiimote orientation for it, so no
  setting is needed.
  Because that stick is also the Joy-Con's only D-pad, it is reported as
  `INPUT_BTN_UP/DOWN/LEFT/RIGHT` in that Joy-Con's own profile (never in the
  unified buttons, so the menu doesn't step through widgets while the stick
  moves the pointer), for apps that want to map it.
* **Battery.** A driver that can read a controller's battery fills
  `hw_battery_level` (0-100) and `hw_charging` in that controller's profile.
  `NxInputDriver` does, for every Switch controller; for a Joy-Con pair, or the
  console's own controls in handheld mode, it reports the lower of the two
  batteries, and charging only when both are. The other drivers leave them at
  zero.
* **Wiimote orientation.** `InputDriver::setWiimoteOrientation()` selects
  `WIIMOTE_ORIENTATION_VERTICAL` or `WIIMOTE_ORIENTATION_HORIZONTAL`; the
  semantic Accept/Cancel triggers resolve to A/B (vertical) or 2/1
  (horizontal) accordingly.
* **Rumble.** `setRumbleEnabled()` turns rumble on or off globally. Menu
  hover feedback is a short (about 33 ms) tick followed by an enforced quiet
  gap (about 100 ms), so quickly moving across buttons doesn't produce a
  continuous buzz. On the Wii U GamePad the tick uses a reduced-amplitude
  pattern, and on Switch it is a light tap of the controller's HD rumble. On
  Linux it goes through `SDL_RumbleGamepad()`, on pads that can rumble.
  A touch has no hover, so it gives no tick; a recognized tap gives `Haptic::Tap` instead, through
  `InputDriver::pulse(channel, Haptic::Tap, sourceHw)`: the lightest pulse the hardware can give (one frame, at a
  lower amplitude than the tick on Switch, and a lighter pattern on the GamePad), only to the device whose screen was
  touched, so a GamePad tap does not buzz a Wiimote on the same channel. A motor that is only on or off gives the
  plain tick. Dragging and flinging give nothing. `GuiButton` gives the tap pulse when it is clicked by a tap and has
  rumble on; a widget that handles taps itself calls `GuiElement::pulseTap()`.
* **Wii U GamePad on Wii.** The vendored `libwiidrc` lets a Wii app read a Wii
  U GamePad as an additional controller.


[Back to the README](../README.md)

## Linux handhelds, wheel and keyboard

A handheld's built-in controls (Steam Deck, ROG Ally, Legion Go and others, see
`drivers/sdl/SdlInputAssign.h`) are not a separate player. They ride on channel 0
and are merged with any external pad there; `InputPadData::handheld`,
`external_pad` and the `handheld_*` battery fields tell them apart for display.
External pads fill channels in the order Steam or SDL numbers them and keep their
channel while connected. The mouse wheel steps through menus. Escape also
reports `INPUT_BTN_ESCAPE`, F1 is Home and Shift is Minus.
