#pragma once

#include <cstdint>

enum class Service : uint8_t {
	Settings,
	Backlight,
	TCP,
	WiFi,
	RoverState,
	Comm,
	UI,
	Input,
	Joystick,
	LED,
	Battery,
	Potentiometers,
	StateMachine,
	LowBattery,
	COUNT
};
