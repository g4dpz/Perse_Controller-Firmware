# Requirements Document

## Introduction

This document specifies the requirements for migrating the Perse Controller Firmware project from its current ESP-IDF native CMake build system to PlatformIO. The migration must preserve the existing multi-target architecture (ESP32-S3 MissionCtrl and ESP32-C3 Basic), all library dependencies, SPIFFS filesystem image generation, conditional compilation, and source structure while gaining PlatformIO's tooling benefits (unified CLI, IDE integration, dependency management).

## Glossary

- **Build_System**: The PlatformIO build configuration defined in `platformio.ini` and any supporting scripts that replace the existing CMakeLists-based ESP-IDF build
- **MissionCtrl_Environment**: The PlatformIO build environment targeting the ESP32-S3 chip for the MissionCtrl hardware variant
- **Basic_Environment**: The PlatformIO build environment targeting the ESP32-C3 chip for the Basic hardware variant
- **SPIFFS_Image**: A filesystem image built from the `spiffs_MissionCtrl` asset directory and flashed to the storage partition
- **Component**: A reusable library consumed by the firmware; currently implemented as ESP-IDF components or git submodules (LovyanGFX, JPEGDEC, Perse-Common, GLM)
- **Partition_Table**: The CSV file (`partitions.csv`) defining flash memory layout including NVS, PHY, factory app, and SPIFFS storage partitions
- **Bootloader_Hook**: Custom C code in `bootloader_components/init/hooks.c` that executes during the ESP-IDF bootloader stage
- **Build_Mode**: A compile-time selection between production firmware and hardware test firmware, currently controlled via Kconfig (`CONFIG_CM_BUILD_FIRMWARE` / `CONFIG_CM_HARDWARE_TEST`)
- **Conditional_Source_Set**: The target-specific source files included or excluded from compilation depending on the active environment (MissionCtrl vs Basic)
- **Native_Test_Environment**: A PlatformIO test environment that compiles and runs tests on the developer's host machine without requiring embedded hardware or the ESP-IDF framework
- **Hysteresis**: A utility class in `main/src/Util/Hysteresis.cpp` that maps an integer input value to a discrete level using configurable thresholds and a margin that resists level changes near boundaries
- **ServiceLocator**: A utility class in `main/src/Util/Services.cpp` that stores and retrieves void pointers indexed by a Service enum, acting as a simple dependency registry

## Requirements

### Requirement 1: PlatformIO Project Configuration

**User Story:** As a developer, I want a `platformio.ini` file that defines both hardware targets as separate environments, so that I can build and flash each variant with a single CLI command.

#### Acceptance Criteria

1. THE Build_System SHALL define a `platformio.ini` file in the project root containing at least two environments named `missionctrl` (for MissionCtrl_Environment) and `basic` (for Basic_Environment)
2. WHEN building MissionCtrl_Environment, THE Build_System SHALL target the `esp32-s3-devkitc-1` board with the `espressif32` platform and `espidf` framework
3. WHEN building Basic_Environment, THE Build_System SHALL target the `esp32-c3-devkitm-1` board with the `espressif32` platform and `espidf` framework
4. THE Build_System SHALL set the C++ standard to C++20 for both environments via compiler flags
5. THE Build_System SHALL pin the `espressif32` platform version to a release that provides ESP-IDF 5.1.x (version 5.1.1 through 5.1.x inclusive) for both environments
6. IF `pio run -e missionctrl` or `pio run -e basic` is invoked and the `platformio.ini` file is missing or contains syntax errors, THEN THE Build_System SHALL exit with a non-zero status code and an error message indicating the configuration problem

### Requirement 2: Conditional Compilation

**User Story:** As a developer, I want the correct preprocessor defines applied per target, so that target-specific code compiles only for its intended hardware.

#### Acceptance Criteria

1. WHEN building MissionCtrl_Environment, THE Build_System SHALL define the preprocessor macro `CTRL_TYPE_MISSIONCTRL` as a project-wide compile definition visible to all compiled source files
2. WHEN building Basic_Environment, THE Build_System SHALL define the preprocessor macro `CTRL_TYPE_BASIC` as a project-wide compile definition visible to all compiled source files
3. WHEN building MissionCtrl_Environment, THE Build_System SHALL define the preprocessor macro `LV_TICK_CUSTOM_SYS_TIME_EXPR=(esp_timer_get_time() / 1000LL)` as a project-wide compile definition
4. WHEN building MissionCtrl_Environment, THE Build_System SHALL NOT define the preprocessor macro `CTRL_TYPE_BASIC`
5. WHEN building Basic_Environment, THE Build_System SHALL NOT define the preprocessor macros `CTRL_TYPE_MISSIONCTRL` or `LV_TICK_CUSTOM_SYS_TIME_EXPR`

### Requirement 3: Conditional Source File Inclusion

**User Story:** As a developer, I want only the source files relevant to each target compiled into that target's binary, so that the firmware size is minimized and irrelevant code does not interfere.

#### Acceptance Criteria

1. WHEN building MissionCtrl_Environment, THE Build_System SHALL compile the MissionCtrl-specific sources: all `.cpp` files recursively under `main/src/GIF/`, `main/src/Screens/`, and `main/src/UISystem/`, plus `main/src/Devices/AW9523.cpp`, `main/src/Devices/Display.cpp`, `main/src/Devices/Backlight.cpp`, `main/src/Devices/Encoders.cpp`, `main/src/Devices/Joystick.cpp`, `main/src/Devices/SingleExpanderLED.cpp`, `main/src/Devices/Potentiometers.cpp`, `main/src/Periph/I2C.cpp`, `main/src/Services/UDPListener.cpp`, and `main/src/Services/Feed.cpp`
2. WHEN building Basic_Environment, THE Build_System SHALL compile the Basic-specific sources: `main/src/Services/StateMachine.cpp`, `main/src/States/PairState.cpp`, and `main/src/States/DriveState.cpp`
3. WHEN building Basic_Environment, THE Build_System SHALL exclude all MissionCtrl-specific source files listed in criterion 1 from compilation
4. WHEN building MissionCtrl_Environment, THE Build_System SHALL exclude all Basic-specific source files listed in criterion 2 from compilation
5. THE Build_System SHALL compile the common source files (top-level `.cpp` files in `main/src/Periph/`, `main/src/Services/`, `main/src/Util/`, `main/src/Devices/`, and `main/src/JigHWTest/` directories, excluding files listed in criteria 1 and 2) for both environments

### Requirement 4: SDK Configuration Per Target

**User Story:** As a developer, I want each target to use its own sdkconfig, so that chip-specific settings (flash size, clock, peripherals) are preserved.

#### Acceptance Criteria

1. WHEN building MissionCtrl_Environment, THE Build_System SHALL use the `sdkconfig.missionctrl` file located in the project root as the SDK configuration source
2. WHEN building Basic_Environment, THE Build_System SHALL use the `sdkconfig.basic` file located in the project root as the SDK configuration source
3. THE Build_System SHALL support sdkconfig defaults merging by accepting a shared `sdkconfig.defaults` file combined with per-environment sdkconfig files, where target-specific options override shared options when the same key appears in both
4. IF the target-specific sdkconfig file specified for the active environment does not exist, THEN THE Build_System SHALL fail the build with an error message indicating the missing configuration file path

### Requirement 5: Library and Component Dependencies

**User Story:** As a developer, I want all external libraries (LovyanGFX, JPEGDEC, Perse-Common, GLM) available to the build, so that the firmware compiles without missing symbols.

#### Acceptance Criteria

1. THE Build_System SHALL compile and link LovyanGFX (from `components/LovyanGFX`) as a dependency of MissionCtrl_Environment such that its headers are resolvable and its symbols are available at link time
2. THE Build_System SHALL compile and link JPEGDEC (from `components/JPEGDEC`) as a dependency of MissionCtrl_Environment such that its headers are resolvable and its symbols are available at link time
3. WHEN building Basic_Environment, THE Build_System SHALL exclude LovyanGFX and JPEGDEC from compilation and linking
4. THE Build_System SHALL compile and link Perse-Common (from `components/Perse-Common`) as a dependency for both MissionCtrl_Environment and Basic_Environment
5. THE Build_System SHALL include the GLM library headers (from `main/lib/glm/glm`) in the include path for both environments
6. THE Build_System SHALL reference LovyanGFX, JPEGDEC, and Perse-Common from their existing git submodule paths under `components/` using PlatformIO's `lib_extra_dirs` or `lib_deps` with local path references
7. WHEN compilation completes for either environment, THE Build_System SHALL produce a firmware binary with zero unresolved symbols from LovyanGFX, JPEGDEC, Perse-Common, or GLM

### Requirement 6: SPIFFS Filesystem Image Generation

**User Story:** As a developer, I want the SPIFFS image built from UI assets and flashed alongside the firmware, so that the MissionCtrl display has access to graphical resources at runtime.

#### Acceptance Criteria

1. WHEN building MissionCtrl_Environment, THE Build_System SHALL generate a SPIFFS filesystem image from the `spiffs_MissionCtrl` directory with a page size of 256 bytes and a total image size of 1968 KB matching the `storage` partition
2. WHEN uploading firmware for MissionCtrl_Environment, THE Build_System SHALL flash the SPIFFS image to the `storage` partition defined in `partitions.csv`
3. THE Build_System SHALL use the partition layout defined in `partitions.csv` (storage partition: SPIFFS, 1968 KB) for image generation
4. WHEN building Basic_Environment, THE Build_System SHALL skip SPIFFS image generation and SPIFFS image flashing
5. IF the `spiffs_MissionCtrl` directory does not exist or is empty, THEN THE Build_System SHALL fail the build with an error message indicating the missing SPIFFS source directory

### Requirement 7: Partition Table

**User Story:** As a developer, I want the custom partition table used for both targets, so that flash memory is allocated identically to the current build.

#### Acceptance Criteria

1. THE Build_System SHALL use the `partitions.csv` file located at the project root as the custom partition table for both environments, with the partition table offset set to 0x10000
2. THE Build_System SHALL produce a partition layout containing exactly four entries in this order: nvs (data/nvs, size 0x6000), phy_init (data/phy, size 0x1000), factory (app/factory, size 2000 KB), and storage (data/spiffs, size 1968 KB)
3. IF the `partitions.csv` file is missing or cannot be parsed, THEN THE Build_System SHALL fail the build with an error message indicating the partition table file is not found or is malformed

### Requirement 8: Bootloader Hooks

**User Story:** As a developer, I want the custom bootloader hooks preserved, so that LEDs are set during early boot on the Basic controller.

#### Acceptance Criteria

1. THE Build_System SHALL include the `bootloader_components/init/hooks.c` file in the bootloader build, ensuring the `bootloader_hooks_include` linker symbol forces inclusion despite weak default symbols
2. WHEN the bootloader executes on Basic hardware (ESP32-C3), THE Bootloader_Hook SHALL configure GPIOs 6, 8, and 9 as outputs, set GPIO 6 high, and set GPIOs 8 and 9 low before application initialization
3. THE Build_System SHALL configure the bootloader component to link against the `hal` ESP-IDF component

### Requirement 9: Build Mode Selection

**User Story:** As a developer, I want to choose between building the production firmware or the hardware test firmware, so that I can validate hardware without modifying source files.

#### Acceptance Criteria

1. THE Build_System SHALL provide a dedicated PlatformIO environment (e.g., `missionctrl_hwtest`) or a build-time flag that selects between production firmware and hardware test firmware, such that only one mode is active per build invocation
2. WHEN building in production mode, THE Build_System SHALL compile `main/main.cpp` as the application entry point and SHALL exclude `examples/HWTest.cpp` from compilation
3. WHEN building in hardware test mode, THE Build_System SHALL compile `examples/HWTest.cpp` as the application entry point and SHALL exclude `main/main.cpp` from compilation
4. THE Build_System SHALL expose build mode selection through either a separate PlatformIO environment definition in `platformio.ini` or a custom build flag (e.g., `-DHWTEST`) passed via `build_flags`, documented in the project README or `platformio.ini` comments
5. IF the developer does not explicitly select hardware test mode, THEN THE Build_System SHALL default to production mode

### Requirement 10: Build and Flash Commands

**User Story:** As a developer, I want to build and flash any target variant using standard PlatformIO CLI commands, so that my workflow is consistent with other PlatformIO projects.

#### Acceptance Criteria

1. WHEN a developer runs `pio run -e missionctrl`, THE Build_System SHALL compile the MissionCtrl firmware and exit with code 0, producing a flashable binary artifact in the build output directory
2. WHEN a developer runs `pio run -e basic`, THE Build_System SHALL compile the Basic firmware and exit with code 0, producing a flashable binary artifact in the build output directory
3. WHEN a developer runs `pio run -e missionctrl -t upload`, THE Build_System SHALL flash the MissionCtrl firmware and SPIFFS image to the connected device
4. WHEN a developer runs `pio run -e basic -t upload`, THE Build_System SHALL flash the Basic firmware to the connected device
5. IF a developer specifies a serial port via the `upload_port` option in `platformio.ini` or the `--upload-port` CLI flag, THEN THE Build_System SHALL use the specified port for flashing instead of the auto-detected port
6. IF an upload command is executed and no device is detected on the target serial port, THEN THE Build_System SHALL exit with a non-zero exit code and output an error message indicating the device connection failure

### Requirement 11: Source Directory Structure Preservation

**User Story:** As a developer, I want source files reorganized into ESP-IDF components while preserving logical groupings, so that conditional compilation uses the native component system and code organization remains coherent.

#### Acceptance Criteria

1. THE Build_System SHALL reorganize target-specific source files into ESP-IDF components (`components/MissionCtrl/` and `components/BasicCtrl/`) while retaining shared source files in `main/src/`
2. THE Build_System SHALL configure `main/src` as an include directory for both environments, accessible to all components via the `main` dependency
3. THE Build_System SHALL preserve the `main/lib/glm` subdirectory as a library include path, referencing `main/lib/glm/glm` for header resolution
4. THE Build_System SHALL maintain logical groupings (Devices, Services, Periph, Screens, UISystem, GIF, States) within each component's `src/` directory, mirroring the original directory structure
5. THE Build_System SHALL keep shared utility code (Util, JigHWTest, common Devices, common Periph, common Services) in `main/src/` so that both target components can depend on it

### Requirement 12: Extra Build Scripts

**User Story:** As a developer, I want PlatformIO build scripts to handle the conditional logic that cannot be expressed in `platformio.ini` alone, so that the migration is functionally complete.

#### Acceptance Criteria

1. IF the conditional source inclusion, SPIFFS image generation, or build mode entry-point selection requires logic beyond static `platformio.ini` directives, THEN THE Build_System SHALL implement that logic in PlatformIO extra scripts written in Python
2. THE Build_System SHALL place extra scripts in a `scripts/` directory at the project root
3. THE Build_System SHALL register each extra script in `platformio.ini` using the `extra_scripts` option within the relevant environment or common section
4. THE Build_System SHALL document, in `platformio.ini` comments or the project README, the purpose of each extra script and any Python package dependencies beyond the PlatformIO built-in SCons environment

### Requirement 13: Unit Testing Support

**User Story:** As a developer, I want unit tests for hardware-independent modules that run on my host machine, so that I can verify logic correctness without flashing to hardware.

#### Acceptance Criteria

1. THE Build_System SHALL define a `native` test environment in `platformio.ini` that targets the host platform and uses the Unity test framework for test execution
2. THE Build_System SHALL provide a `test/` directory at the project root following PlatformIO test conventions, containing test source files for hardware-independent modules
3. WHEN a developer runs `pio test -e native`, THE Build_System SHALL compile and execute all tests in the `test/` directory on the host machine and report pass/fail results with a zero exit code on success and a non-zero exit code on failure
4. THE Build_System SHALL include unit tests for the Hysteresis class that verify level transitions respect configured thresholds and margin values, that the `update` method returns the correct level for values within, at, and across boundaries, and that the `reset` method correctly determines the level for a given input value
5. THE Build_System SHALL include unit tests for the ServiceLocator class that verify `set` followed by `get` returns the registered pointer, that `get` for an unregistered service returns nullptr, and that `set` with a new pointer for an existing service overwrites the previous registration
6. THE Build_System SHALL configure the `native` environment to compile test source files together with only the source files under test (Hysteresis.cpp and Services.cpp), excluding hardware-dependent code, ESP-IDF framework headers, and FreeRTOS dependencies
7. IF a test file fails to compile due to missing hardware dependencies, THEN THE Build_System SHALL report a compile error indicating the unresolved dependency rather than silently skipping the test
