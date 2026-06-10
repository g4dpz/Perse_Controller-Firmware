# Software Architecture — Perse Controller Firmware

## Overview

The Perse Controller Firmware is an ESP-IDF application that runs on a handheld controller for CircuitMess's Perseverance educational rover kit. The controller remotely drives the rover, controls a robotic arm, adjusts camera angle, and displays a live JPEG camera feed on a TFT screen.

Two hardware variants share this codebase:

| Variant | Chip | Key Features |
|---------|------|-------------|
| **MissionCtrl** | ESP32-S3 | 128×128 TFT display, joystick, 3 rotary encoders, potentiometers, I2C LED expander, live camera feed |
| **Basic** | ESP32-C3 | Directional buttons, indicator LEDs, no display |

## Build System

Built with [PlatformIO](https://platformio.org/) using the ESP-IDF framework (v5.1.x). Conditional compilation uses ESP-IDF's native component system with `EXCLUDE_COMPONENTS`.

```
pio run -e missionctrl       # Build MissionCtrl (ESP32-S3)
pio run -e basic             # Build Basic (ESP32-C3)
pio test -e native           # Run host-side unit tests
```

## Project Structure

```
Perse_Controller-Firmware/
├── platformio.ini               # Build configuration (5 environments)
├── CMakeLists.txt               # Root ESP-IDF project file
├── partitions.csv               # Flash memory layout
├── sdkconfig.missionctrl        # ESP32-S3 SDK configuration
├── sdkconfig.basic              # ESP32-C3 SDK configuration
│
├── components/                  # ESP-IDF components
│   ├── MissionCtrl/             # MissionCtrl-only sources
│   │   └── src/
│   │       ├── Devices/         # AW9523, Display, Backlight, Encoders, Joystick, etc.
│   │       ├── GIF/             # GIF decoder and sprite rendering
│   │       ├── Periph/          # I2C driver
│   │       ├── Screens/         # IntroScreen, DriveScreen, PairScreen, ShutdownScreen
│   │       ├── Services/        # UDPListener, Feed (camera stream decoder)
│   │       └── UISystem/        # Element, Screen, UIThread, Modal, Labels, Images
│   ├── BasicCtrl/               # Basic-only sources
│   │   └── src/
│   │       ├── Services/        # StateMachine
│   │       └── States/          # PairState, DriveState
│   ├── LovyanGFX/               # Display driver library (submodule)
│   ├── JPEGDEC/                 # JPEG decoder library (submodule)
│   └── Perse-Common/            # Shared protocol definitions (submodule)
│
├── main/                        # Shared/common sources (both targets)
│   ├── main.cpp                 # Production entry point
│   ├── CMakeLists.txt           # Component registration
│   ├── src/
│   │   ├── Devices/             # Battery, Input, SingleLED, SinglePwmLED
│   │   ├── JigHWTest/           # Production hardware test jig
│   │   ├── Periph/              # ADC, PWM, SPIFFS, Timer, WiFiSTA
│   │   ├── Services/            # Comm, TCPClient, RoverState, LEDService, Settings, etc.
│   │   ├── Util/                # Events, Threaded, ServiceLocator, Hysteresis, etc.
│   │   ├── Color.h              # Color type definition
│   │   └── Pins.hpp             # GPIO pin assignments per target
│   └── lib/
│       └── glm/                 # Math library (submodule)
│
├── examples/
│   └── HWTest.cpp               # Hardware test entry point
├── spiffs_MissionCtrl/          # SPIFFS filesystem assets (images, GIFs)
├── bootloader_components/       # Custom bootloader hooks
│   └── init/hooks.c
└── test/                        # Host-side unit tests
    ├── test_hysteresis/
    └── test_service_locator/
```

## Architectural Patterns

### Service Locator

A global `ServiceLocator` instance (`Services`) provides runtime discovery of subsystems. Components register themselves at startup and retrieve dependencies by `Service` enum:

```cpp
Services.set(Service::Battery, battery);
Services.set(Service::Comm, comm);

// Later, anywhere in the code:
auto* comm = (Comm*) Services.get(Service::Comm);
```

### Event Bus (Publish/Subscribe)

An event system built on FreeRTOS queues allows loose coupling between producers and consumers:

```cpp
// Producer
Events::post(Facility::Input, inputData);

// Consumer
EventQueue queue(10);
Events::listen(Facility::Input, &queue);
Event evt;
queue.get(evt, portMAX_DELAY);
```

Facilities: Input, Encoders, Potentiometers, WiFiSTA, TCP, Comm, RoverState, Battery, Pair.

### Threaded Base Class

All concurrent subsystems inherit from `Threaded`, which manages FreeRTOS task lifecycle:

```cpp
class Comm : private Threaded {
protected:
    void loop() override; // Called repeatedly by the task
};
```

Variants: `ThreadedClosure` (lambda-based), `SleepyThreaded` (periodic with pause/resume).

### Component-Based Conditional Compilation

Target-specific code lives in separate ESP-IDF components. The build system excludes irrelevant components per target:

- **MissionCtrl build**: Includes `MissionCtrl`, `LovyanGFX`, `JPEGDEC`. Excludes `BasicCtrl`.
- **Basic build**: Includes `BasicCtrl`. Excludes `MissionCtrl`, `LovyanGFX`, `JPEGDEC`.

Shared code uses `#ifdef CTRL_TYPE_MISSIONCTRL` / `#elifdef CTRL_TYPE_BASIC` for the few places where conditional behavior is needed within common files.

## Communication Architecture

```
┌─────────────────────┐              ┌─────────────────────┐
│    Controller       │              │       Rover         │
│                     │              │                     │
│  WiFiSTA ──────────────WiFi AP────────── WiFi AP        │
│                     │              │                     │
│  TCPClient ────────────TCP─────────────── TCP Server    │
│  (commands)         │              │   (commands)        │
│                     │              │                     │
│  UDPListener ──────────UDP─────────────── UDP Sender    │
│  (camera feed)      │              │   (JPEG frames)    │
└─────────────────────┘              └─────────────────────┘
```

**TCP Control Channel** — Bidirectional binary protocol (`ControlPacket`: type + data byte):
- Controller → Rover: DriveDir, Headlights, ArmPos, ArmPinch, CameraRotation, FeedQuality, Emergency, Audio
- Rover → Controller: Battery, state confirmations, ModulePlug/ModuleData, NoFeed

**UDP Video Feed** — Unidirectional JPEG frames + `DriveInfo` metadata. Triple-buffered decode pipeline with dedicated read and decode tasks.

## UI System (MissionCtrl only)

Custom UI framework (not LVGL):

- **UIThread** — Dedicated FreeRTOS task at 40fps (25ms frame time)
- **Screen** — Base class with `loop()`/`draw()` lifecycle and `transition()` for navigation
- **Element** / **ElementContainer** — Composable tree (ImageElement, LabelElement, AnimElement, Modal)
- **Screen flow**: IntroScreen → PairScreen → DriveScreen (→ ShutdownScreen if battery critical)

The DriveScreen displays the live camera feed, rover/controller battery, motor speeds, signal strength, arm/pinch/camera controls, panic mode overlay, and pluggable sensor module widgets.

## Component Dependency Graph

```
┌──────────────┐    ┌──────────────┐
│  MissionCtrl │    │   BasicCtrl  │
└──────┬───────┘    └──────┬───────┘
       │                   │
       │    ┌──────────────┤
       │    │              │
       ▼    ▼              ▼
┌──────────────┐    ┌──────────────┐
│     main     │    │ Perse-Common │
└──────┬───────┘    └──────────────┘
       │
       ▼
┌──────────────┐
│ Perse-Common │
└──────────────┘

MissionCtrl also depends on:
├── LovyanGFX (display driver)
└── JPEGDEC (camera feed decoder)
```

## Data Flow

### Startup Sequence (MissionCtrl)

1. `app_main()` → `init()`
2. Hardware version check, jig detection
3. ADC, Battery, I2C, AW9523 (LED expander) initialization
4. NVS, SPIFFS, Settings
5. WiFi, TCP, RoverState, Comm, Input, Encoders, Joystick
6. Display, Backlight, UIThread, Potentiometers
7. UIThread starts with IntroScreen
8. Battery monitoring begins (shutdown callback registered)

### Drive Mode Data Flow

```
Joystick → DriveDir calculation → Comm.sendDriveDir() → TCP → Rover
Rover → TCP → Comm.loop() → Events::post(Facility::Comm) → DriveScreen
Rover → UDP → Feed.readLoop() → Feed.decodeLoop() → DriveScreen.preDraw()
Encoders → Events → DriveScreen → Comm.sendArmPos/Pinch/CameraRotation()
```

## Power Management

- Battery voltage monitored via ADC with shutdown threshold
- Deep sleep with GPIO hold (backlight pin on S3, LED pin on C3)
- Pre-shutdown sequence: fade display, turn off LEDs, delay for I2C completion
- Inactivity service monitors input for auto-shutdown

## Testing

- **Unit tests** (`pio test -e native`): Hysteresis and ServiceLocator tested on host with Unity
- **Hardware test jig** (`_hwtest` environments): Production validation via serial protocol
- **No on-device unit tests**: Most code is hardware-coupled; testing is hardware-in-the-loop

## Key Files Reference

| File | Purpose |
|------|---------|
| `main/main.cpp` | Application entry point and initialization |
| `main/src/Pins.hpp` | GPIO assignments (conditional per target) |
| `main/src/Util/Events.h` | Event bus (pub/sub) |
| `main/src/Util/Services.h` | Service locator registry |
| `main/src/Util/Threaded.h` | FreeRTOS task base class |
| `main/src/Services/Comm.h` | TCP command protocol handler |
| `components/MissionCtrl/src/Services/Feed.h` | UDP camera feed decoder |
| `components/MissionCtrl/src/Screens/DriveScreen/DriveScreen.h` | Main operational UI |
| `components/MissionCtrl/src/UISystem/Screen.h` | UI framework base class |
| `components/Perse-Common/src/CommData.h` | Shared protocol definitions |
