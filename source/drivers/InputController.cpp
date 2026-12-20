/****************************************************************************
 * Platform Abstraction Layer
 * Daryl Borth 2026
 * InputController.cpp
 ***************************************************************************/

#include <cmath>
#include "InputController.h"
#include "Platform.h"

InputController* controller[4] = {nullptr, nullptr, nullptr, nullptr};

void InitUserInputControllers()
{
	for(int i = 0; i < 4; i++)
	{
		if(!controller[i])
			controller[i] = new InputController(i);
	}
}

InputController::InputController(int ch) : 
	channel(ch),
	sideways(false),
	scrollTimer(0.0f),
	internalScrollTimer(0.0f)
{}

//! The legacy view of touch, for everything that only knows a pointer and an A button
void InputController::applyTouch() {
	const TouchGesture& g = touchRecognizer.gesture();

	// A tap clicks on release: A goes down on the frame it lifts and up on the next. Never on touch-down, so the start of a
	// swipe cannot click. A sideways Wiimote's primary button is 2, so that goes too.
	const uint32_t a = INPUT_BTN_A | (sideways ? (uint32_t)INPUT_BTN_2 : 0u);
	if (g.tapped) {
		currentData.buttons_d |= a;
		currentData.buttons_h |= a;
	} else if (g.tapReleased) {
		currentData.buttons_r |= a;
	}

	if (g.pointerShown) {
		currentData.validPointer = true;
		currentData.isTouch = true;
		currentData.cursor_x = g.pointerX;
		currentData.cursor_y = g.pointerY;
		currentData.cursor_angle = 0.0f;
	} else if (g.active || g.ended) {
		// A drag is not a pointer: nothing hovers, rumbles or clicks under it
		currentData.validPointer = false;
		currentData.isTouch = false;
	}
}

void InputController::update(const InputPadData& data, float deltaTime) {
	currentData = data;
	lastDeltaTime = deltaTime;

	touchRecognizer.update(data.touchCount > 0 ? &data.touch[0] : nullptr, deltaTime);
	applyTouch();

	// Advance the scroll timer
	internalScrollTimer += deltaTime;

	// If no directional inputs are held, reset the scroll timer completely
	if (currentData.buttons_h == 0 &&
		std::abs(currentData.stickX) < STICK_DEADZONE &&
		std::abs(currentData.stickY) < STICK_DEADZONE) {
		internalScrollTimer = 0.0f;
	}
}

bool InputController::processDirection(uint32_t logicalButtonMask, float stickAxis, bool isPositiveAxis) const {
	bool isPressedDown = (currentData.buttons_d & logicalButtonMask);
	bool isHeld = (currentData.buttons_h & logicalButtonMask);
	bool isStickActive = isPositiveAxis ? (stickAxis > STICK_DEADZONE) : (stickAxis < -STICK_DEADZONE);

	// Initial press fires immediately
	if (isPressedDown) {
		internalScrollTimer = 0.0f; // Reset timer on fresh press
		return true;
	}

	// If it's held down (or stick pushed), evaluate the repeat delay
	if (isHeld || isStickActive) {
		if (internalScrollTimer >= SCROLL_DELAY_INITIAL) {
			// Re-trigger and step back the timer by the loop amount so it triggers again soon
			internalScrollTimer -= SCROLL_DELAY_LOOP;
			return true;
		}
	}

	return false;
}

bool InputController::isPrimaryPressed() const {
	uint32_t targetBtn = sideways ? INPUT_BTN_2 : INPUT_BTN_A;
	return (currentData.buttons_d & targetBtn);
}

bool InputController::isSecondaryPressed() const {
	uint32_t targetBtn = sideways ? INPUT_BTN_1 : INPUT_BTN_B;
	return (currentData.buttons_d & targetBtn);
}

bool InputController::isPressed(uint32_t logicalButtonMask) const {
	return (currentData.buttons_d & logicalButtonMask);
}

bool InputController::isHeld(uint32_t logicalButtonMask) const {
	return (currentData.buttons_h & logicalButtonMask);
}

bool InputController::up() const {
	uint32_t targetBtn = sideways ? INPUT_BTN_RIGHT : INPUT_BTN_UP;
	return processDirection(targetBtn, currentData.stickY, true);
}

bool InputController::down() const {
	uint32_t targetBtn = sideways ? INPUT_BTN_LEFT : INPUT_BTN_DOWN;
	return processDirection(targetBtn, currentData.stickY, false);
}

bool InputController::left() const {
	uint32_t targetBtn = sideways ? INPUT_BTN_UP : INPUT_BTN_LEFT;
	return processDirection(targetBtn, currentData.stickX, false);
}

bool InputController::right() const {
	uint32_t targetBtn = sideways ? INPUT_BTN_DOWN : INPUT_BTN_RIGHT;
	return processDirection(targetBtn, currentData.stickX, true);
}

void InputController::setContinuousRumble(bool continuous) {
	platform->getInput()->setContinuousRumble(channel, continuous);
}
