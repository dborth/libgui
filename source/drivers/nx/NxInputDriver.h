/****************************************************************************
 * Platform Abstraction Layer (Nintendo Switch driver)
 * Daryl Borth 2026
 * NxInputDriver.h
 ***************************************************************************/
#pragma once
#include "NxSwitch.h"
#include "../InputDriver.h"
#include "../InputData.h"

//!Switch InputDriver: libnx pad for up to four players (Pro Controller, Joy-Cons used
//!as a dual pair or in handheld mode) and the touch screen on channel 0. Everything is
//!reported through the INPUT_HW_SWITCH profile. Touch is mapped onto the unified
//!cursor and button fields the same way the Wii U GamePad's is: touch down, held and
//!released synthesize INPUT_BTN_A.
//!
//!A single Joy-Con held sideways is not remapped yet, so its buttons are reported as
//!the physical ones. HOME is reserved by the system and never reaches the app.
//!\ingroup grp_nx
class NxInputDriver : public InputDriver {
	public:
		NxInputDriver();
		~NxInputDriver() override;
		void init() override;
		void shutdown() override;
		void update() override;
		void setRumble(int channel, bool rumble) override;
		void setContinuousRumble(int channel, bool continuous) override;
		void stopAllRumble() override;

	private:
		static const int kChannels = 4;
		static const int kMaxHandles = 2;

		void refreshVibrationDevices(int channel);
		void sendVibration(int channel, bool on, float amplitude);

		PadState pads[kChannels];
		HidVibrationDeviceHandle vibHandles[kChannels][kMaxHandles];
		int vibHandleCount[kChannels];
		u32 vibStyle[kChannels];     //!< style set the handles were created for, 0 = none yet
		bool vibHandheld[kChannels];
		bool vibLastOn[kChannels];

		bool rumbleRequest[kChannels];
		int menuRumbleFrames[kChannels];      // frames left in the current menu "tick" (0 = idle)
		int menuRumbleGapFrames[kChannels];   // frames left in the enforced silent gap after a tick
		bool continuousRumble[kChannels];
		int continuousRumbleCount[kChannels]; // consecutive frames the motor has been driven
		int silenceFrames[kChannels];         // frames left in the forced rest after a long continuous run

		bool touchedPrev;
		bool touchReady;
};
