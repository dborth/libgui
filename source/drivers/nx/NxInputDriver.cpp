/****************************************************************************
 * Platform Abstraction Layer (Nintendo Switch driver)
 * Daryl Borth 2026
 * NxInputDriver.cpp
 ***************************************************************************/
#include "NxInputDriver.h"
#include "../Platform.h"
#include "../InputController.h"
#include <cmath>
#include <cstring>

// The touch screen reports in the handheld panel's 1280x720 pixels
static const float kTouchWidth = 1280.0f;
static const float kTouchHeight = 720.0f;

// libnx reports sticks as signed 16 bit
static const float kStickMax = 32767.0f;

static inline float clampf(float v, float lo, float hi) {
	return (v < lo) ? lo : (v > hi) ? hi : v;
}

static uint32_t MapPadToGeneric(u64 buttons) {
	uint32_t mask = INPUT_BTN_NONE;
	if (buttons & HidNpadButton_A)      mask |= INPUT_BTN_A;
	if (buttons & HidNpadButton_B)      mask |= INPUT_BTN_B;
	if (buttons & HidNpadButton_X)      mask |= INPUT_BTN_X;
	if (buttons & HidNpadButton_Y)      mask |= INPUT_BTN_Y;
	if (buttons & HidNpadButton_Up)     mask |= INPUT_BTN_UP;
	if (buttons & HidNpadButton_Down)   mask |= INPUT_BTN_DOWN;
	if (buttons & HidNpadButton_Left)   mask |= INPUT_BTN_LEFT;
	if (buttons & HidNpadButton_Right)  mask |= INPUT_BTN_RIGHT;
	if (buttons & HidNpadButton_Plus)   mask |= INPUT_BTN_PLUS;
	if (buttons & HidNpadButton_Minus)  mask |= INPUT_BTN_MINUS;
	if (buttons & HidNpadButton_L)      mask |= INPUT_TRIGGER_L;
	if (buttons & HidNpadButton_R)      mask |= INPUT_TRIGGER_R;
	if (buttons & HidNpadButton_ZL)     mask |= INPUT_TRIGGER_ZL;
	if (buttons & HidNpadButton_ZR)     mask |= INPUT_TRIGGER_ZR;
	if (buttons & HidNpadButton_StickL) mask |= INPUT_THUMB_L;
	if (buttons & HidNpadButton_StickR) mask |= INPUT_THUMB_R;
	return mask;
}

NxInputDriver::NxInputDriver()
	: touchedPrev(false), touchReady(false)
{
	memset(pads, 0, sizeof(pads));
	memset(vibHandles, 0, sizeof(vibHandles));
	for (int i = 0; i < kChannels; i++) {
		vibHandleCount[i] = 0;
		vibStyle[i] = 0;
		vibHandheld[i] = false;
		vibLastOn[i] = false;
		rumbleRequest[i] = false;
		menuRumbleFrames[i] = 0;
		menuRumbleGapFrames[i] = 0;
		continuousRumble[i] = false;
		continuousRumbleCount[i] = 0;
		silenceFrames[i] = 0;
	}
}

NxInputDriver::~NxInputDriver() {}

void NxInputDriver::init() {
	padConfigureInput(kChannels, HidNpadStyleSet_NpadStandard);

	// Player 1 also takes the console's own controls in handheld mode
	padInitialize(&pads[0], HidNpadIdType_No1, HidNpadIdType_Handheld);
	padInitialize(&pads[1], HidNpadIdType_No2);
	padInitialize(&pads[2], HidNpadIdType_No3);
	padInitialize(&pads[3], HidNpadIdType_No4);

	hidInitializeTouchScreen();
	touchReady = true;

	InitUserInputControllers();
}

void NxInputDriver::shutdown() {
	stopAllRumble();
}

// The vibration handles depend on which kind of controller is in use, so they are made
// again whenever that changes (a controller swapped, handheld mode entered)
void NxInputDriver::refreshVibrationDevices(int channel) {
	const PadState& pad = pads[channel];
	const bool handheld = padIsHandheld(&pad);
	const u32 style = padGetStyleSet(&pad);

	if (vibStyle[channel] == style && vibHandheld[channel] == handheld && vibStyle[channel] != 0)
		return;

	vibStyle[channel] = style;
	vibHandheld[channel] = handheld;
	vibHandleCount[channel] = 0;

	HidNpadIdType id = (HidNpadIdType)(HidNpadIdType_No1 + channel);
	HidNpadStyleTag tag;
	int count = 2;

	if (handheld) {
		id = HidNpadIdType_Handheld;
		tag = HidNpadStyleTag_NpadHandheld;
	} else if (style & HidNpadStyleTag_NpadFullKey) {
		tag = HidNpadStyleTag_NpadFullKey;
	} else if (style & HidNpadStyleTag_NpadJoyDual) {
		tag = HidNpadStyleTag_NpadJoyDual;
	} else if (style & HidNpadStyleTag_NpadJoyLeft) {
		tag = HidNpadStyleTag_NpadJoyLeft;
		count = 1;
	} else if (style & HidNpadStyleTag_NpadJoyRight) {
		tag = HidNpadStyleTag_NpadJoyRight;
		count = 1;
	} else {
		return; // nothing connected, or a style without vibration
	}

	if (R_SUCCEEDED(hidInitializeVibrationDevices(vibHandles[channel], count, id, tag)))
		vibHandleCount[channel] = count;
}

void NxInputDriver::sendVibration(int channel, bool on, float amplitude) {
	if (vibHandleCount[channel] == 0 || (!on && !vibLastOn[channel]))
		return;

	HidVibrationValue value;
	value.amp_low = on ? amplitude : 0.0f;
	value.freq_low = 160.0f;
	value.amp_high = on ? amplitude : 0.0f;
	value.freq_high = 320.0f;

	HidVibrationValue values[kMaxHandles] = { value, value };
	hidSendVibrationValues(vibHandles[channel], values, vibHandleCount[channel]);
	vibLastOn[channel] = on;
}

void NxInputDriver::setRumble(int channel, bool rumble) {
	if (channel >= 0 && channel < kChannels && rumble)
		rumbleRequest[channel] = true;
}

void NxInputDriver::setContinuousRumble(int channel, bool continuous) {
	if (channel >= 0 && channel < kChannels)
		continuousRumble[channel] = continuous;
}

void NxInputDriver::stopAllRumble() {
	for (int i = 0; i < kChannels; i++) {
		rumbleRequest[i] = false;
		menuRumbleFrames[i] = 0;
		menuRumbleGapFrames[i] = 0;
		continuousRumble[i] = false;
		continuousRumbleCount[i] = 0;
		silenceFrames[i] = 0;
		vibLastOn[i] = true; // forces the stop to be sent even if we think it is already off
		sendVibration(i, false, 0.0f);
	}
}

void NxInputDriver::update() {
	const float screenWidth = (float)platform->getVideo()->getScreenWidth();
	const float screenHeight = (float)platform->getVideo()->getScreenHeight();
	const float deltaTime = platform->getVideo()->getDeltaTime();

	// Touch is read once and belongs to channel 0
	bool touching = false;
	float touchX = 0.0f, touchY = 0.0f;
	if (touchReady) {
		HidTouchScreenState touch = {};
		if (hidGetTouchScreenStates(&touch, 1) > 0 && touch.count > 0) {
			touching = true;
			touchX = clampf(touch.touches[0].x / kTouchWidth, 0.0f, 1.0f) * screenWidth;
			touchY = clampf(touch.touches[0].y / kTouchHeight, 0.0f, 1.0f) * screenHeight;
		}
	}

	for (int i = 0; i < kChannels; i++) {
		PadState& pad = pads[i];
		padUpdate(&pad);

		InputPadData padData;
		const uint32_t sw = INPUT_HW_SWITCH;

		if (padIsConnected(&pad)) {
			padData.hw_connected[sw] = true;
			padData.hw_buttons_d[sw] = MapPadToGeneric(padGetButtonsDown(&pad));
			padData.hw_buttons_h[sw] = MapPadToGeneric(padGetButtons(&pad));
			padData.hw_buttons_r[sw] = MapPadToGeneric(padGetButtonsUp(&pad));

			const HidAnalogStickState left = padGetStickPos(&pad, 0);
			const HidAnalogStickState right = padGetStickPos(&pad, 1);
			padData.hw_stickX[sw]    = clampf(left.x / kStickMax, -1.0f, 1.0f);
			padData.hw_stickY[sw]    = clampf(left.y / kStickMax, -1.0f, 1.0f);
			padData.hw_substickX[sw] = clampf(right.x / kStickMax, -1.0f, 1.0f);
			padData.hw_substickY[sw] = clampf(right.y / kStickMax, -1.0f, 1.0f);
		}

		if (i == 0) {
			// Touch down/held/up synthesizes the primary button, so touch drives the UI like a pointer click
			if (touching) {
				padData.hw_connected[sw] = true;
				padData.validPointer = true;
				padData.isTouch = true;
				padData.cursor_x = touchX;
				padData.cursor_y = touchY;
				padData.hw_buttons_h[sw] |= INPUT_BTN_A;
				if (!touchedPrev)
					padData.hw_buttons_d[sw] |= INPUT_BTN_A;
			} else if (touchedPrev) {
				padData.hw_connected[sw] = true;
				padData.hw_buttons_r[sw] |= INPUT_BTN_A;
			}
			touchedPrev = touching;
		}

		controller[i]->setSideways(false);

		// Merge the aggregate state
		for (uint32_t hw = 0; hw < INPUT_HW_MAX; hw++) {
			if (!padData.hw_connected[hw]) continue;
			padData.buttons_d |= padData.hw_buttons_d[hw];
			padData.buttons_h |= padData.hw_buttons_h[hw];
			padData.buttons_r |= padData.hw_buttons_r[hw];
			if (std::abs(padData.hw_stickX[hw]) > std::abs(padData.stickX))          padData.stickX = padData.hw_stickX[hw];
			if (std::abs(padData.hw_stickY[hw]) > std::abs(padData.stickY))          padData.stickY = padData.hw_stickY[hw];
			if (std::abs(padData.hw_substickX[hw]) > std::abs(padData.substickX))    padData.substickX = padData.hw_substickX[hw];
			if (std::abs(padData.hw_substickY[hw]) > std::abs(padData.substickY))    padData.substickY = padData.hw_substickY[hw];
		}

		controller[i]->update(padData, deltaTime);

		// Menu (hover) rumble: a short tick with an enforced silent gap afterward
		static constexpr int kMenuRumbleOnFrames = 2;   // ~33ms motor-on burst
		static constexpr int kMenuRumbleGapFrames = 6;  // ~100ms enforced silence after a tick

		if (rumbleRequest[i]) {
			rumbleRequest[i] = false;
			if (menuRumbleFrames[i] == 0 && menuRumbleGapFrames[i] == 0)
				menuRumbleFrames[i] = kMenuRumbleOnFrames;
		}

		const bool menuWantRumble = menuRumbleFrames[i] > 0;
		if (menuRumbleFrames[i] > 0) {
			menuRumbleFrames[i]--;
			if (menuRumbleFrames[i] == 0) menuRumbleGapFrames[i] = kMenuRumbleGapFrames;
		} else if (menuRumbleGapFrames[i] > 0) {
			menuRumbleGapFrames[i]--;
		}

		const bool wantRumble = menuWantRumble || continuousRumble[i];
		bool motorOn = false;

		// Never drive the motor for more than ~70 consecutive frames; force a short rest first
		if (silenceFrames[i] > 0) {
			silenceFrames[i]--;
			continuousRumbleCount[i] = 0;
		} else if (wantRumble && isRumbleEnabled()) {
			if (++continuousRumbleCount[i] > 70) {
				silenceFrames[i] = 5;
				continuousRumbleCount[i] = 0;
			} else {
				motorOn = true;
			}
		} else {
			continuousRumbleCount[i] = 0;
		}

		refreshVibrationDevices(i);
		// A light tap for menu ticks, full strength for real force feedback
		sendVibration(i, motorOn, continuousRumble[i] ? 1.0f : 0.4f);
	}
}
