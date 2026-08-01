#pragma once

#include <cstdint>

enum class LED : uint8_t {
	Power,
	Pair,
	Warning,
#ifdef CTRL_TYPE_MISSIONCTRL
	PanicLeft,
	PanicRight,
	CamL4,
	CamL3,
	CamL2,
	CamL1,
	CamCenter,
	CamR1,
	CamR2,
	CamR3,
	CamR4,
	Arm,
	ArmUp,
	ArmDown,
	Light,
	PinchOpen,
	PinchClose,
#elifdef CTRL_TYPE_BASIC
	SoundLight,
	ArmPinch,
	Navigation,
#endif
	COUNT
};
