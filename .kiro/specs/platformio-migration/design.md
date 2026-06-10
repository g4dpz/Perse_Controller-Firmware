# Design Document: PlatformIO Migration

## Overview

This design describes the migration of the Perse Controller Firmware from ESP-IDF native CMake to PlatformIO while preserving the dual-target architecture (ESP32-S3 MissionCtrl and ESP32-C3 Basic), all library dependencies, SPIFFS filesystem generation, conditional compilation, custom bootloader hooks, and build mode selection.

The migration replaces the monolithic `main/CMakeLists.txt` build logic with PlatformIO's `platformio.ini` configuration combined with ESP-IDF's native **component system** for conditional source inclusion. Instead of Python extra scripts manipulating `src_filter`, source files are reorganized into three ESP-IDF components: `MissionCtrl`, `BasicCtrl`, and `Common` (main). Each build environment uses `EXCLUDE_COMPONENTS` to exclude the irrelevant target component, leveraging ESP-IDF's native mechanism for conditional compilation.

### Design Decisions

| Decision | Rationale |
|----------|-----------|
| Reorganize sources into ESP-IDF components | ESP-IDF's component system handles conditional inclusion natively via `EXCLUDE_COMPONENTS`; no Python scripts needed for source filtering |
| `components/MissionCtrl/` for MissionCtrl-only sources | Groups all display, UI, GIF, and MissionCtrl-specific device drivers into a self-contained component with explicit dependencies |
| `components/BasicCtrl/` for Basic-only sources | Groups state machine and state files into a component excluded from MissionCtrl builds |
| Keep shared code in `main/` | Common sources (Periph, Services, Util, Devices, JigHWTest) remain in the main component; avoids unnecessary restructuring of shared code |
| Separate environments per target (not build flags) | Cleaner UX: `pio run -e missionctrl` vs `pio run -e basic` rather than passing `-D` flags |
| Dedicated `_hwtest` environments for hardware test mode | Avoids error-prone flag toggling; each environment is self-contained |
| Use `board_build.cmake_extra_args` for bootloader components | PlatformIO passes these through to ESP-IDF CMake, enabling `EXTRA_COMPONENT_DIRS` |

## Architecture

```mermaid
graph TD
    subgraph "platformio.ini"
        ENV_COM[env: common settings]
        ENV_MC[env:missionctrl]
        ENV_BASIC[env:basic]
        ENV_MC_HW[env:missionctrl_hwtest]
        ENV_BASIC_HW[env:basic_hwtest]
    end

    subgraph "ESP-IDF Components"
        COMP_MC[components/MissionCtrl/]
        COMP_BASIC[components/BasicCtrl/]
        COMP_GFX[components/LovyanGFX/]
        COMP_JPEG[components/JPEGDEC/]
        COMP_COMMON_LIB[components/Perse-Common/]
    end

    subgraph "Main Component"
        MAIN_SRC[main/src/** shared sources]
        MAIN_LIB[main/lib/glm]
        MAIN_ENTRY[main/main.cpp]
    end

    subgraph "Other"
        EXAMPLES[examples/HWTest.cpp]
        BOOT[bootloader_components/]
        SPIFFS_DIR[spiffs_MissionCtrl/]
    end

    ENV_MC -->|includes| COMP_MC
    ENV_MC -->|includes| COMP_GFX
    ENV_MC -->|includes| COMP_JPEG
    ENV_MC -->|EXCLUDE_COMPONENTS| COMP_BASIC
    ENV_BASIC -->|includes| COMP_BASIC
    ENV_BASIC -->|EXCLUDE_COMPONENTS| COMP_MC
    ENV_BASIC -->|EXCLUDE_COMPONENTS| COMP_GFX
    ENV_BASIC -->|EXCLUDE_COMPONENTS| COMP_JPEG
    COMP_MC --> MAIN_SRC
    COMP_BASIC --> MAIN_SRC
```

### Build Flow

1. PlatformIO reads `platformio.ini`, selects the target environment
2. ESP-IDF CMake discovers all components in `components/` directory
3. `EXCLUDE_COMPONENTS` CMake variable (set via `board_build.cmake_extra_args`) excludes irrelevant components per environment
4. Each component's `CMakeLists.txt` registers its own sources and declares dependencies
5. The `main` component compiles shared sources and the entry point
6. For MissionCtrl: SPIFFS image generation uses PlatformIO's built-in filesystem support
7. PlatformIO produces a flashable binary (and SPIFFS image for MissionCtrl)

### Component Dependency Graph

```mermaid
graph LR
    MAIN[main] --> PERSE[Perse-Common]
    MC[MissionCtrl] --> MAIN
    MC --> LOVYAN[LovyanGFX]
    MC --> JPEG[JPEGDEC]
    MC --> PERSE
    BASIC[BasicCtrl] --> MAIN
    BASIC --> PERSE
```

## Components and Interfaces

### 1. `platformio.ini` — Build Configuration

The central configuration file defines shared settings and per-environment overrides. The key change from a script-based approach is that conditional source inclusion is handled entirely by `EXCLUDE_COMPONENTS`.

```ini
[platformio]
default_envs = missionctrl

[env]
platform = espressif32@6.5.0
framework = espidf
board_build.partitions = partitions.csv
build_flags =
    -std=gnu++20
build_unflags =
    -std=gnu++17
    -std=gnu++11

[env:missionctrl]
board = esp32-s3-devkitc-1
board_build.cmake_extra_args =
    -DEXTRA_COMPONENT_DIRS=${PROJECT_DIR}/bootloader_components
    -DEXCLUDE_COMPONENTS=BasicCtrl
build_flags =
    ${env.build_flags}
    -DCTRL_TYPE_MISSIONCTRL
    -DLV_TICK_CUSTOM_SYS_TIME_EXPR=(esp_timer_get_time()/1000LL)
board_build.filesystem = spiffs
custom_spiffs_data_dir = spiffs_MissionCtrl

[env:basic]
board = esp32-c3-devkitm-1
board_build.cmake_extra_args =
    -DEXTRA_COMPONENT_DIRS=${PROJECT_DIR}/bootloader_components
    -DEXCLUDE_COMPONENTS=MissionCtrl;LovyanGFX;JPEGDEC;BasicCtrl_excluded_placeholder
build_flags =
    ${env.build_flags}
    -DCTRL_TYPE_BASIC

[env:missionctrl_hwtest]
extends = env:missionctrl
build_flags =
    ${env:missionctrl.build_flags}
    -DHWTEST

[env:basic_hwtest]
extends = env:basic
build_flags =
    ${env:basic.build_flags}
    -DHWTEST
```

**Note on EXCLUDE_COMPONENTS for Basic:** The Basic environment excludes `MissionCtrl`, `LovyanGFX`, and `JPEGDEC`. The `BasicCtrl` component is included. This is the inverse for MissionCtrl which excludes `BasicCtrl` but includes `MissionCtrl`, `LovyanGFX`, and `JPEGDEC`.

**Corrected Basic environment:**
```ini
[env:basic]
board = esp32-c3-devkitm-1
board_build.cmake_extra_args =
    -DEXTRA_COMPONENT_DIRS=${PROJECT_DIR}/bootloader_components
    -DEXCLUDE_COMPONENTS=MissionCtrl;LovyanGFX;JPEGDEC
build_flags =
    ${env.build_flags}
    -DCTRL_TYPE_BASIC
```

### 2. `components/MissionCtrl/` — MissionCtrl Component

An ESP-IDF component containing all sources exclusive to the MissionCtrl (ESP32-S3) build.

**`components/MissionCtrl/CMakeLists.txt`:**
```cmake
file(GLOB_RECURSE SRCS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
)

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "src"
    REQUIRES main LovyanGFX JPEGDEC Perse-Common
)
```

**Source files (moved from `main/src/`):**
- `src/GIF/` — GIF.cpp, GIFSprite.cpp, gifdec.cpp (+ headers)
- `src/Screens/` — All screen files (IntroScreen, DriveScreen, Pair, etc.)
- `src/UISystem/` — All UI framework files (Element, Screen, UIThread, etc.)
- `src/Devices/AW9523.cpp` (+.h)
- `src/Devices/Display.cpp` (+.h)
- `src/Devices/Backlight.cpp` (+.h)
- `src/Devices/Encoders.cpp` (+.h)
- `src/Devices/Joystick.cpp` (+.h)
- `src/Devices/SingleExpanderLED.cpp` (+.h)
- `src/Devices/Potentiometers.cpp` (+.h)
- `src/Periph/I2C.cpp` (+.h)
- `src/Services/UDPListener.cpp` (+.h)
- `src/Services/Feed.cpp` (+.h)

### 3. `components/BasicCtrl/` — Basic Controller Component

An ESP-IDF component containing all sources exclusive to the Basic (ESP32-C3) build.

**`components/BasicCtrl/CMakeLists.txt`:**
```cmake
set(SRCS
    "src/Services/StateMachine.cpp"
    "src/States/PairState.cpp"
    "src/States/DriveState.cpp"
)

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "src"
    REQUIRES main Perse-Common
)
```

**Source files (moved from `main/src/`):**
- `src/Services/StateMachine.cpp` (+.h)
- `src/States/PairState.cpp` (+.h)
- `src/States/DriveState.cpp` (+.h)

### 4. `main/` — Main (Common) Component

The `main` component retains all shared sources that are compiled for both environments. This includes peripherals (except I2C), most services, utilities, devices, and JigHWTest.

**`main/CMakeLists.txt` (rewritten for PlatformIO):**
```cmake
file(GLOB PERIPH_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Periph/*.cpp")
file(GLOB SERVICES_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Services/*.cpp")
file(GLOB UTIL_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Util/*.cpp")
file(GLOB DEVICE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Devices/*.cpp")
file(GLOB JIG_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/JigHWTest/*.cpp")

set(SOURCES
    ${PERIPH_SOURCES}
    ${SERVICES_SOURCES}
    ${UTIL_SOURCES}
    ${DEVICE_SOURCES}
    ${JIG_SOURCES}
)

# Entry point selection
if(CONFIG_CM_HARDWARE_TEST OR DEFINED HWTEST)
    set(ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/../examples/HWTest.cpp")
else()
    set(ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
endif()

# Common libs
file(GLOB_RECURSE COMMON_LIBS
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/glm/src/**.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/glm/src/**.c"
)

idf_component_register(
    SRCS ${ENTRY} ${SOURCES} ${COMMON_LIBS}
    INCLUDE_DIRS "src" "lib/glm/glm"
    REQUIRES Perse-Common
)
```

**Shared source files remaining in `main/src/`:**
- `Periph/` — ADC.cpp, PWM.cpp, SPIFFS.cpp, Timer.cpp, WiFiSTA.cpp (I2C moves to MissionCtrl)
- `Services/` — ADCReader.cpp, BatteryLowService.cpp, Comm.cpp, InactivityService.cpp, LEDService.cpp, PairService.cpp, RoverState.cpp, Settings.cpp, TCPClient.cpp (UDPListener, Feed, StateMachine move out)
- `Util/` — all files (Events, HWVersion, Hysteresis, LED functions, Queue, RamFile, Services, stdafx, Threaded)
- `Devices/` — Battery.cpp, Input.cpp, SingleLED.cpp, SinglePwmLED.cpp (target-specific devices move out)
- `JigHWTest/` — JigHWTest.cpp, SPIFFSChecksum.hpp
- `Color.h`, `Pins.hpp`

### 5. ESP-IDF Library Component Integration

PlatformIO's ESP-IDF framework automatically discovers components in the `components/` directory. The existing submodule layout plus the new target components:

| Component | Path | Environments |
|-----------|------|-------------|
| MissionCtrl | `components/MissionCtrl` | missionctrl only |
| BasicCtrl | `components/BasicCtrl` | basic only |
| LovyanGFX | `components/LovyanGFX` | missionctrl only |
| JPEGDEC | `components/JPEGDEC` | missionctrl only |
| Perse-Common | `components/Perse-Common` | both |

For Basic builds, `EXCLUDE_COMPONENTS=MissionCtrl;LovyanGFX;JPEGDEC` is passed via CMake.
For MissionCtrl builds, `EXCLUDE_COMPONENTS=BasicCtrl` is passed via CMake.

### 6. Bootloader Components

The `bootloader_components/init/` directory contains custom bootloader hooks. PlatformIO passes `EXTRA_COMPONENT_DIRS` to the ESP-IDF CMake system via `board_build.cmake_extra_args`. The existing `CMakeLists.txt` in `bootloader_components/init/` already registers the component with a `hal` dependency and the linker symbol forcing inclusion.

### 7. Build Mode Selection (Entry Point)

Build mode is handled in the `main/CMakeLists.txt` by checking for the `HWTEST` define. When building `missionctrl_hwtest` or `basic_hwtest` environments, the `-DHWTEST` flag is present, causing `examples/HWTest.cpp` to be compiled as the entry point instead of `main/main.cpp`.

Alternatively, PlatformIO's `extra_scripts` can set a CMake cache variable:

```ini
extra_scripts = pre:scripts/set_hwtest.py
```

Where `scripts/set_hwtest.py` is a minimal script (if CMake define passthrough is insufficient):
```python
Import("env")
if "HWTEST" in env.Flatten(env.get("CPPDEFINES", [])):
    env.Append(BUILD_FLAGS=["-DCM_HARDWARE_TEST=1"])
```

However, the preferred approach is to handle this entirely in `main/CMakeLists.txt` using a compile definition check, eliminating the need for any Python scripts.

## Data Models

### Project File Layout (post-migration)

```
Perse_Controller-Firmware/
├── platformio.ini                    # NEW: PlatformIO configuration
├── partitions.csv                    # Existing: flash layout
├── sdkconfig.missionctrl            # Existing: ESP32-S3 SDK config
├── sdkconfig.basic                  # Existing: ESP32-C3 SDK config
├── sdkconfig.defaults               # Optional: shared defaults
├── bootloader_components/           # Existing: custom bootloader
│   └── init/
│       ├── CMakeLists.txt
│       └── hooks.c
├── components/                      # MODIFIED: ESP-IDF components
│   ├── MissionCtrl/                 # NEW: MissionCtrl-specific sources
│   │   ├── CMakeLists.txt
│   │   └── src/
│   │       ├── Devices/
│   │       │   ├── AW9523.cpp/.h
│   │       │   ├── Display.cpp/.h
│   │       │   ├── Backlight.cpp/.h
│   │       │   ├── Encoders.cpp/.h
│   │       │   ├── Joystick.cpp/.h
│   │       │   ├── SingleExpanderLED.cpp/.h
│   │       │   └── Potentiometers.cpp/.h
│   │       ├── GIF/
│   │       │   ├── GIF.cpp/.h
│   │       │   ├── GIFSprite.cpp/.h
│   │       │   └── gifdec.cpp/.h
│   │       ├── Periph/
│   │       │   └── I2C.cpp/.h
│   │       ├── Screens/
│   │       │   ├── IntroScreen.cpp/.h
│   │       │   ├── DriveScreen/
│   │       │   └── Pair/
│   │       ├── Services/
│   │       │   ├── UDPListener.cpp/.h
│   │       │   └── Feed.cpp/.h
│   │       └── UISystem/
│   │           ├── AnimElement.cpp/.h
│   │           ├── Element.cpp/.h
│   │           ├── ElementContainer.cpp/.h
│   │           ├── ImageElement.cpp/.h
│   │           ├── LabelElement.cpp/.h
│   │           ├── Modal.cpp/.h
│   │           ├── Screen.cpp/.h
│   │           └── UIThread.cpp/.h
│   ├── BasicCtrl/                   # NEW: Basic-specific sources
│   │   ├── CMakeLists.txt
│   │   └── src/
│   │       ├── Services/
│   │       │   └── StateMachine.cpp/.h
│   │       └── States/
│   │           ├── PairState.cpp/.h
│   │           └── DriveState.cpp/.h
│   ├── LovyanGFX/                   # Existing: submodule
│   ├── JPEGDEC/                     # Existing: submodule
│   └── Perse-Common/                # Existing: submodule
├── main/                            # MODIFIED: shared/common sources only
│   ├── CMakeLists.txt               # Rewritten for component registration
│   ├── main.cpp                     # Production entry point
│   ├── Kconfig.projbuild
│   ├── src/
│   │   ├── Devices/                 # Shared devices only
│   │   │   ├── Battery.cpp/.h
│   │   │   ├── Input.cpp/.h
│   │   │   ├── SingleLED.cpp/.h
│   │   │   └── SinglePwmLED.cpp/.h
│   │   ├── JigHWTest/
│   │   │   ├── JigHWTest.cpp/.h
│   │   │   └── SPIFFSChecksum.hpp
│   │   ├── Periph/                  # Shared peripherals (no I2C)
│   │   │   ├── ADC.cpp/.h
│   │   │   ├── PWM.cpp/.h
│   │   │   ├── SPIFFS.cpp/.h
│   │   │   ├── Timer.cpp/.h
│   │   │   └── WiFiSTA.cpp/.h
│   │   ├── Services/                # Shared services only
│   │   │   ├── ADCReader.cpp/.h
│   │   │   ├── BatteryLowService.cpp/.h
│   │   │   ├── Comm.cpp/.h
│   │   │   ├── InactivityService.cpp/.h
│   │   │   ├── LEDService.cpp/.h
│   │   │   ├── PairService.cpp/.h
│   │   │   ├── RoverState.cpp/.h
│   │   │   ├── Settings.cpp/.h
│   │   │   └── TCPClient.cpp/.h
│   │   ├── Util/                    # All utility files
│   │   │   ├── Events.cpp/.h
│   │   │   ├── HWVersion.cpp/.h
│   │   │   ├── Hysteresis.cpp/.h
│   │   │   ├── LEDBlinkFunction.cpp/.h
│   │   │   ├── LEDBreatheFunction.cpp/.h
│   │   │   ├── LEDFunction.cpp/.h
│   │   │   ├── Queue.h
│   │   │   ├── RamFile.cpp/.h
│   │   │   ├── Services.cpp/.h
│   │   │   ├── stdafx.cpp/.h
│   │   │   └── Threaded.cpp/.h
│   │   ├── Color.h
│   │   └── Pins.hpp
│   └── lib/
│       └── glm/
├── examples/                        # Existing: HW test entry
│   └── HWTest.cpp
├── spiffs_MissionCtrl/             # Existing: SPIFFS assets
└── CMakeLists.txt                   # Top-level project CMakeLists (updated)
```

### Source File Migration Map

Files move from `main/src/` into their respective components:

| Original Path | New Path | Component |
|--------------|----------|-----------|
| `main/src/GIF/*` | `components/MissionCtrl/src/GIF/*` | MissionCtrl |
| `main/src/Screens/*` | `components/MissionCtrl/src/Screens/*` | MissionCtrl |
| `main/src/UISystem/*` | `components/MissionCtrl/src/UISystem/*` | MissionCtrl |
| `main/src/Devices/AW9523.*` | `components/MissionCtrl/src/Devices/AW9523.*` | MissionCtrl |
| `main/src/Devices/Display.*` | `components/MissionCtrl/src/Devices/Display.*` | MissionCtrl |
| `main/src/Devices/Backlight.*` | `components/MissionCtrl/src/Devices/Backlight.*` | MissionCtrl |
| `main/src/Devices/Encoders.*` | `components/MissionCtrl/src/Devices/Encoders.*` | MissionCtrl |
| `main/src/Devices/Joystick.*` | `components/MissionCtrl/src/Devices/Joystick.*` | MissionCtrl |
| `main/src/Devices/SingleExpanderLED.*` | `components/MissionCtrl/src/Devices/SingleExpanderLED.*` | MissionCtrl |
| `main/src/Devices/Potentiometers.*` | `components/MissionCtrl/src/Devices/Potentiometers.*` | MissionCtrl |
| `main/src/Periph/I2C.*` | `components/MissionCtrl/src/Periph/I2C.*` | MissionCtrl |
| `main/src/Services/UDPListener.*` | `components/MissionCtrl/src/Services/UDPListener.*` | MissionCtrl |
| `main/src/Services/Feed.*` | `components/MissionCtrl/src/Services/Feed.*` | MissionCtrl |
| `main/src/Services/StateMachine.*` | `components/BasicCtrl/src/Services/StateMachine.*` | BasicCtrl |
| `main/src/States/*` | `components/BasicCtrl/src/States/*` | BasicCtrl |
| All other `main/src/*` files | Remain in `main/src/` | main (shared) |

### Partition Table (`partitions.csv`)

```csv
# Name,    Type, SubType,  Offset,   Size
nvs,       data, nvs,      ,         0x6000
phy_init,  data, phy,      ,         0x1000
factory,   app,  factory,  0x10000,  2000K
storage,   data, spiffs,   ,         1968K
```

### Environment-to-Configuration Mapping

| Property | missionctrl | basic |
|----------|-------------|-------|
| Board | esp32-s3-devkitc-1 | esp32-c3-devkitm-1 |
| sdkconfig | sdkconfig.missionctrl | sdkconfig.basic |
| Defines | CTRL_TYPE_MISSIONCTRL, LV_TICK_CUSTOM_SYS_TIME_EXPR | CTRL_TYPE_BASIC |
| Components included | MissionCtrl, LovyanGFX, JPEGDEC, Perse-Common, main | BasicCtrl, Perse-Common, main |
| Components excluded | BasicCtrl | MissionCtrl, LovyanGFX, JPEGDEC |
| SPIFFS | Yes (spiffs_MissionCtrl) | No |

### Include Path Resolution

With files moved into components, include paths need to be consistent. Each component registers its `src/` as an include directory. The `main` component's `src/` include directory provides shared headers to all dependent components.

Headers used across boundaries (e.g., `Pins.hpp`, `Util/Services.h`) remain in `main/src/` and are accessible because both `MissionCtrl` and `BasicCtrl` declare `main` as a dependency via `REQUIRES`.

## Correctness Properties

*A property is a characteristic or behavior that should hold true across all valid executions of a system — essentially, a formal statement about what the system should do. Properties serve as the bridge between human-readable specifications and machine-verifiable correctness guarantees.*

The following properties are build system invariants. Because the inputs are a fixed set of environment names (not a large random space), these are verified via integration tests rather than property-based testing with randomized inputs. They are expressed as universal invariants that must hold for every successful build invocation.

### Property 1: MissionCtrl build always produces a binary targeting ESP32-S3

*For any* successful build of the `missionctrl` environment, the output binary SHALL target the ESP32-S3 architecture and the build SHALL have used `sdkconfig.missionctrl` as the SDK configuration source.

**Validates: Requirements 1.2, 4.1**

### Property 2: Basic build always produces a binary targeting ESP32-C3

*For any* successful build of the `basic` environment, the output binary SHALL target the ESP32-C3 architecture and the build SHALL have used `sdkconfig.basic` as the SDK configuration source.

**Validates: Requirements 1.3, 4.2**

### Property 3: Preprocessor define mutual exclusion

*For any* successful build of either environment, exactly one of `CTRL_TYPE_MISSIONCTRL` or `CTRL_TYPE_BASIC` SHALL be defined — never both, never neither.

**Validates: Requirements 2.1, 2.2, 2.4, 2.5**

### Property 4: Basic build never links MissionCtrl, LovyanGFX, or JPEGDEC symbols

*For any* successful build of the `basic` environment, the resulting binary SHALL contain zero symbols originating from the MissionCtrl, LovyanGFX, or JPEGDEC components.

**Validates: Requirements 5.3, 3.3**

### Property 5: Component exclusion mutual exclusion

*For any* successful build of the `missionctrl` environment, the BasicCtrl component SHALL not be compiled; and *for any* successful build of the `basic` environment, the MissionCtrl component SHALL not be compiled.

**Validates: Requirements 3.3, 3.4**

### Property 6: SPIFFS image produced only for MissionCtrl

*For any* successful build of the `missionctrl` environment, a SPIFFS image artifact SHALL exist in the output directory with size matching the storage partition (1968 KB); and *for any* successful build of the `basic` environment, no SPIFFS image artifact SHALL be present.

**Validates: Requirements 6.1, 6.4**

### Property 7: Entry point determined by build mode

*For any* successful build of a production environment (missionctrl or basic), `main/main.cpp` SHALL be the compiled entry point and `examples/HWTest.cpp` SHALL be excluded; and *for any* successful build of a hardware test environment (missionctrl_hwtest or basic_hwtest), `examples/HWTest.cpp` SHALL be the compiled entry point and `main/main.cpp` SHALL be excluded.

**Validates: Requirements 9.2, 9.3**

### Property 8: Zero unresolved symbols for any successful build

*For any* successful build of any environment, the linker stage SHALL complete with zero unresolved external symbols — all references to LovyanGFX, JPEGDEC, Perse-Common, and GLM (as applicable per environment) SHALL be fully resolved.

**Validates: Requirements 5.7**

### Property 9: Hysteresis level stability within margin band

*For any* valid Hysteresis instance (with ordered thresholds and positive margin) and *for any* sequence of input values that remain within the current level's inner bounds (lower threshold + margin to upper threshold - margin), calling `update()` SHALL return the same level throughout the sequence without transition.

**Validates: Requirements 13.4**

### Property 10: Hysteresis reset produces history-independent level

*For any* valid Hysteresis instance and *for any* input value, calling `reset(val)` SHALL return the same level regardless of the instance's prior update history — the result depends only on the thresholds and the input value, not on `currentLevel`.

**Validates: Requirements 13.4**

### Property 11: ServiceLocator set/get round-trip

*For any* Service enum value `s` and *for any* non-null pointer `p`, after calling `set(s, p)`, calling `get(s)` SHALL return exactly `p`. If `set(s, p2)` is subsequently called, `get(s)` SHALL return `p2`.

**Validates: Requirements 13.5**

### Property 12: ServiceLocator returns nullptr for unregistered services

*For any* Service enum value `s` that has never been passed to `set()`, calling `get(s)` SHALL return `nullptr`.

**Validates: Requirements 13.5**

## Unit Testing Support (Native Host Tests)

### Overview

The project includes a `native` PlatformIO environment for running unit tests on the developer's host machine. This allows testing hardware-independent logic (pure C++ classes) without needing an ESP32 board, the ESP-IDF framework, or FreeRTOS. The two initial targets are the `Hysteresis` class and the `ServiceLocator` class, both self-contained utilities with no hardware dependencies.

### Native Environment Configuration

```ini
[env:native]
platform = native
test_framework = unity
build_flags = -std=c++20
test_build_src = true
build_src_filter =
    +<main/src/Util/Hysteresis.cpp>
    +<main/src/Util/Services.cpp>
```

Key points:
- `platform = native` compiles for the host (x86_64/ARM64) using the system's GCC/Clang
- `test_framework = unity` uses the Unity C test framework (bundled with PlatformIO)
- `test_build_src = true` compiles production source files alongside tests
- `build_src_filter` limits compiled production sources to only the files under test, avoiding any ESP-IDF or FreeRTOS dependencies
- `build_flags = -std=c++20` matches the C++ standard used by the embedded environments

### Test Directory Structure

```
test/
├── test_hysteresis/
│   └── test_hysteresis.cpp
└── test_service_locator/
    └── test_service_locator.cpp
```

PlatformIO discovers test suites by directory name under `test/`. Each subdirectory is compiled and executed as a separate test binary.

### Test Suite: `test_hysteresis`

Tests the `Hysteresis` class (`main/src/Util/Hysteresis.cpp`). The class depends only on `<vector>` and `<initializer_list>` — fully self-contained.

**What is tested:**

1. **Level stays stable within a range** — Calling `update()` with values that remain within the current level's threshold boundaries (including margin) should not change the reported level.

2. **Level transitions when value crosses threshold + margin** — When `update()` receives a value beyond the current level's outer margin boundary, the level should transition to the correct new level found by `findLevel()`.

3. **Margin prevents premature transitions (stickiness)** — A value that crosses the raw threshold but stays within the margin band should NOT trigger a transition. For example, with thresholds `{0, 100, 200}` and margin 5, a value of 102 while at level 0 should remain at level 0 (because upper bound is 100 + 5 = 105).

4. **`reset()` finds the correct level without hysteresis** — `reset(val)` should always return the level corresponding to the range containing `val`, regardless of the current level state. This is equivalent to a fresh lookup with no history.

5. **Edge cases: values at exact thresholds** — Values exactly at a threshold boundary should resolve to the level that contains that threshold as its lower or upper bound.

6. **Edge cases: values beyond min/max** — Values below the minimum threshold or above the maximum threshold should clamp to level 0 or `LevelCount - 1` respectively.

### Test Suite: `test_service_locator`

Tests the `ServiceLocator` class (`main/src/Util/Services.cpp`). The class depends only on `<unordered_map>` — fully self-contained.

**What is tested:**

1. **Set then get returns correct pointer** — After calling `set(service, ptr)`, calling `get(service)` should return exactly `ptr`.

2. **Get unregistered service returns nullptr** — Calling `get(service)` for a service that has never been `set()` should return `nullptr`.

3. **Overwrite existing registration** — Calling `set(service, ptr2)` after a previous `set(service, ptr1)` should cause `get(service)` to return `ptr2`, not `ptr1`.

### Integration with PlatformIO

- **Command**: `pio test -e native` runs all tests on the host
- **No ESP-IDF framework needed** — the native platform uses the system toolchain directly
- **No FreeRTOS** — tests compile without any RTOS headers or task primitives
- **Self-contained dependencies** — `Hysteresis` needs only `<vector>` and `<initializer_list>`; `ServiceLocator` needs only `<unordered_map>`
- **CI-friendly** — runs in any environment with a C++20-capable compiler, no hardware required
- **Exit codes** — zero on all tests passing, non-zero on any failure (standard PlatformIO/Unity behavior)

### Design Rationale

| Decision | Rationale |
|----------|-----------|
| Unity framework | PlatformIO's native test support bundles Unity; lightweight, C-compatible, widely used in embedded |
| `build_src_filter` for isolation | Only compiles production files that are actually under test; prevents accidental ESP-IDF header pulls |
| Separate test directories per module | PlatformIO compiles each as an independent binary; failures in one don't block others |
| `test_build_src = true` | Compiles production `.cpp` files so tests can link against real implementations, not mocks |
| C++20 in native env | Matches embedded environments; ensures code compiles identically on host and target |

## Error Handling

### Build Configuration Errors

| Error Condition | Behavior |
|----------------|----------|
| Missing `platformio.ini` | PlatformIO CLI exits non-zero with "Could not find `platformio.ini`" |
| Invalid environment name | PlatformIO exits non-zero: "Unknown environment" |
| Missing sdkconfig file | ESP-IDF CMake fails: "sdkconfig file not found at path..." |
| Missing `partitions.csv` | ESP-IDF CMake fails: "Partition table file not found" |
| Missing `spiffs_MissionCtrl/` directory | SPIFFS build step fails with "data directory not found" error |
| Unresolved symbols at link time | Linker exits non-zero with undefined reference errors |
| Missing component submodule | CMake component registration fails: "No SRCS found for component" |
| Component not found in EXCLUDE_COMPONENTS | ESP-IDF emits a warning but continues; build proceeds normally |
| Circular component dependency | ESP-IDF CMake fails with dependency cycle error |

### Component CMakeLists Errors

Each component's `CMakeLists.txt` must:
- List all source files (via glob or explicit list)
- Declare all inter-component dependencies via `REQUIRES` or `PRIV_REQUIRES`
- Missing dependencies result in compile errors (headers not found) or link errors (undefined symbols)

### SPIFFS Generation Errors

- If `spiffs_MissionCtrl/` is empty, PlatformIO's mkspiffs tool produces an empty image — validate directory contents as a pre-build check
- If partition size doesn't match image size, the flash upload will fail at runtime (partition bounds check)

## Testing Strategy

### Property-Based Testing Applicability

The build system migration itself (Requirements 1–12) is configuration and infrastructure — not suitable for PBT. However, Requirement 13 introduces unit tests for two pure C++ classes (`Hysteresis` and `ServiceLocator`) that ARE suitable for property-based testing:

- **Hysteresis**: Pure function with a large input space (arbitrary threshold lists, margin values, and input sequences). Universal invariants hold across all valid inputs.
- **ServiceLocator**: Simple key-value registry with clear round-trip and identity properties.

For the build system requirements (1–12), integration and smoke tests remain the appropriate strategy — there is no meaningful input variation where 100+ iterations would discover more bugs than a single execution.

For the unit-testable modules (Requirement 13), property-based testing using a library like [RapidCheck](https://github.com/emil-e/rapidcheck) (C++ PBT library) or equivalent would validate Properties 9–12 with 100+ generated inputs per property. However, since the native environment uses Unity (a C test framework), the initial implementation uses example-based tests covering the key scenarios. A future enhancement could add RapidCheck as a dependency for the native environment to enable true PBT.

### Test Approach

**Unit Tests (native host — `pio test -e native`):**
- Hysteresis level stability: values within a range's inner bounds produce a stable level
- Hysteresis transitions: values crossing threshold ± margin produce the correct new level
- Hysteresis margin stickiness: values between raw threshold and margin boundary don't trigger transitions
- Hysteresis reset: always finds the correct level regardless of history
- Hysteresis edge cases: exact threshold values, values beyond min/max
- ServiceLocator set/get round-trip: registered pointer is retrievable
- ServiceLocator nullptr: unregistered services return nullptr
- ServiceLocator overwrite: re-registering replaces the previous pointer

**Integration Tests (build system — requires PlatformIO + toolchains):**
- Run `pio run -e missionctrl` and verify exit code 0 and binary output existence
- Run `pio run -e basic` and verify exit code 0 and binary output existence
- Run `pio run -e missionctrl_hwtest` and verify it compiles with HWTest.cpp as entry
- Verify SPIFFS image is generated for missionctrl and not for basic
- Verify that Basic builds exclude MissionCtrl/LovyanGFX/JPEGDEC components (check build log for "Excluding components")
- Verify that MissionCtrl builds exclude BasicCtrl component

**Smoke Tests:**
- `platformio.ini` parses without errors (`pio project config`)
- sdkconfig files exist and are valid
- `partitions.csv` is parseable
- `spiffs_MissionCtrl/` directory exists and is non-empty
- All component submodules are initialized
- `components/MissionCtrl/CMakeLists.txt` exists and is valid
- `components/BasicCtrl/CMakeLists.txt` exists and is valid

**Configuration Validation Tests:**
- Parse `platformio.ini` and assert expected environment names exist
- Assert build_flags contain correct `-D` defines per environment
- Assert `board` values match expected targets
- Assert `EXCLUDE_COMPONENTS` is correctly set per environment
- Assert component `REQUIRES` declarations match expected dependency graph

**Manual Verification (not automatable):**
- Flash to real hardware and verify boot behavior
- Verify SPIFFS assets are accessible at runtime
- Verify bootloader hooks execute (LED state on Basic hardware)
- Verify include paths resolve correctly after file moves

### Test Execution

**Native unit tests** run via `pio test -e native` and require only a C++20-capable host compiler. These can run in any CI environment without hardware.

**Build integration tests** should be implemented as shell scripts or a simple Python test harness that:
1. Runs PlatformIO commands in a CI environment
2. Checks exit codes and output artifacts
3. Optionally parses the generated binary with `esptool.py` to verify partition layout
4. Parses CMake output to confirm component exclusion messages

No test framework like pytest is strictly necessary — the tests are build invocations with exit code assertions. However, a `tests/test_build.py` using `subprocess` and `pytest` would provide structured reporting if desired.
