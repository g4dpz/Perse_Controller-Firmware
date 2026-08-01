#pragma once

#include <cstdint>

enum class Facility : uint8_t {
	Input,
	Encoders,
	Potentiometers,
	WiFiSTA,
	TCP,
	Comm,
	RoverState,
	Battery,
	Pair
};
