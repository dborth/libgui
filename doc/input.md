# Input

Every driver's `update()` builds one platform-independent `InputPadData` per
channel per frame: a unified button bitmask (pressed / held / released) that
is a superset of every supported controller, plus per-hardware-profile copies
(GameCube pad, Wiimote, Nunchuk, Classic Controller, Wii U Pro Controller,
Wii U GamePad, Switch Pro Controller, Switch Joy-Con pair, and a single left
or right Joy-Con) so a controller made of several parts - for example a Wiimote
with a Nunchuk - reports each part separately before they are merged. It also
carries the pointer position and angle, whether the pointer is valid, and
whether it came from touch. A persistent `InputController` per channel turns
that into what widgets consume: analog deadzone, directional repeat and scroll
delay timing, and Wiimote orientation, so none of that logic is duplicated per
platform.

* **Pointer smoothing.** The Wii U driver filters the Wiimote IR pointer with
  a One Euro Filter (`OneEuroFilter.h`), which smooths heavily while the
  pointer is nearly still and backs off as it moves faster - a steady cursor
  at rest without lag on fast sweeps.
* **Touch.** The Wii U GamePad and the Switch touch screen work the same
  way: touch positions are scaled onto the design canvas and delivered as
  pointer input; touch-down, hold, and release act as A-button press, hold,
  and release, so touch-driven widgets behave like a pointer click. On Switch
  touch belongs to channel 0 and is kept out of the hardware profiles.
* **HOME button.** On Wii U the HOME button is delivered to the app as an
  ordinary `INPUT_BTN_HOME` press, and the system HOME menu overlay doesn't
  open on its own, so the app decides what HOME does.
  `WutInputDriver::openHomeButtonOverlay()` opens the overlay on demand (the
  demo's "Wii U Overlay" button). On Switch the system keeps HOME for itself
  and it never reaches the app, so an app that needs a way into its own menu
  has to offer one on another button.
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
  pattern, and on Switch it is a light tap of the controller's HD rumble.
* **Wii U GamePad on Wii.** The vendored `libwiidrc` lets a Wii app read a Wii
  U GamePad as an additional controller.


[Back to the README](../README.md)
