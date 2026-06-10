# Implementation Plan: PlatformIO Migration (Component-Based Architecture)

## Overview

Migrate the Perse Controller Firmware from ESP-IDF native CMake to PlatformIO using ESP-IDF's component system for conditional source inclusion. Source files are reorganized into `components/MissionCtrl/` and `components/BasicCtrl/` with shared code remaining in `main/`. Each build environment uses `EXCLUDE_COMPONENTS` to exclude irrelevant target components — no Python extra scripts needed for source filtering.

## Tasks

- [x] 1. Create component directory structure and CMakeLists.txt files
  - [x] 1.1 Create `components/MissionCtrl/` directory structure and CMakeLists.txt
    - Create directory tree: `components/MissionCtrl/src/Devices/`, `components/MissionCtrl/src/GIF/`, `components/MissionCtrl/src/Periph/`, `components/MissionCtrl/src/Screens/DriveScreen/Modules/`, `components/MissionCtrl/src/Screens/Pair/`, `components/MissionCtrl/src/Services/`, `components/MissionCtrl/src/UISystem/`
    - Create `components/MissionCtrl/CMakeLists.txt` using `file(GLOB_RECURSE ...)` to collect all `.cpp` and `.c` files under `src/`, register with `idf_component_register(SRCS ... INCLUDE_DIRS "src" REQUIRES main LovyanGFX JPEGDEC Perse-Common)`
    - _Requirements: 3.1, 3.4, 5.1, 5.2_

  - [x] 1.2 Create `components/BasicCtrl/` directory structure and CMakeLists.txt
    - Create directory tree: `components/BasicCtrl/src/Services/`, `components/BasicCtrl/src/States/`
    - Create `components/BasicCtrl/CMakeLists.txt` with explicit source list: `src/Services/StateMachine.cpp`, `src/States/PairState.cpp`, `src/States/DriveState.cpp`; register with `idf_component_register(SRCS ... INCLUDE_DIRS "src" REQUIRES main Perse-Common)`
    - _Requirements: 3.2, 3.3_

- [x] 2. Move source files into components
  - [x] 2.1 Move MissionCtrl-specific device sources to `components/MissionCtrl/src/Devices/`
    - Move from `main/src/Devices/`: AW9523.cpp/.h, Display.cpp/.h, Backlight.cpp/.h, Encoders.cpp/.h, Joystick.cpp/.h, SingleExpanderLED.cpp/.h, Potentiometers.cpp/.h
    - _Requirements: 3.1, 3.3_

  - [x] 2.2 Move GIF sources to `components/MissionCtrl/src/GIF/`
    - Move from `main/src/GIF/`: GIF.cpp/.h, GIFSprite.cpp/.h, gifdec.cpp/.h
    - _Requirements: 3.1_

  - [x] 2.3 Move Screen sources to `components/MissionCtrl/src/Screens/`
    - Move from `main/src/Screens/`: IntroScreen.cpp/.h, DriveScreen/ (all files including Modules/), Pair/ (all files)
    - _Requirements: 3.1_

  - [x] 2.4 Move UISystem sources to `components/MissionCtrl/src/UISystem/`
    - Move from `main/src/UISystem/`: AnimElement.cpp/.h, Element.cpp/.h, ElementContainer.cpp/.h, ImageElement.cpp/.h, LabelElement.cpp/.h, Modal.cpp/.h, Screen.cpp/.h, UIThread.cpp/.h
    - _Requirements: 3.1_

  - [x] 2.5 Move MissionCtrl-specific peripheral and service sources
    - Move `main/src/Periph/I2C.cpp` and `I2C.h` to `components/MissionCtrl/src/Periph/`
    - Move `main/src/Services/UDPListener.cpp` and `UDPListener.h` to `components/MissionCtrl/src/Services/`
    - Move `main/src/Services/Feed.cpp` and `Feed.h` to `components/MissionCtrl/src/Services/`
    - _Requirements: 3.1, 3.4_

  - [x] 2.6 Move BasicCtrl-specific sources to `components/BasicCtrl/`
    - Move `main/src/Services/StateMachine.cpp` and `StateMachine.h` to `components/BasicCtrl/src/Services/`
    - Move `main/src/States/PairState.cpp`, `PairState.h`, `DriveState.cpp`, `DriveState.h` to `components/BasicCtrl/src/States/`
    - _Requirements: 3.2, 3.3_

- [x] 3. Rewrite main/CMakeLists.txt for shared-only sources
  - [x] 3.1 Rewrite `main/CMakeLists.txt` to register only shared sources
    - Glob shared sources from `src/Periph/*.cpp`, `src/Services/*.cpp`, `src/Util/*.cpp`, `src/Devices/*.cpp`, `src/JigHWTest/*.cpp`
    - Implement entry point selection: use `main.cpp` by default, switch to `../examples/HWTest.cpp` when `HWTEST` is defined or `CONFIG_CM_HARDWARE_TEST` is set
    - Include GLM library sources via glob from `lib/glm/src/`
    - Register with `idf_component_register(SRCS ... INCLUDE_DIRS "src" "lib/glm/glm" REQUIRES Perse-Common)`
    - _Requirements: 3.5, 5.5, 9.2, 9.3, 9.5_

- [x] 4. Checkpoint - Verify component structure
  - Ensure all source files are in their correct locations, all CMakeLists.txt files are valid, and no orphaned files remain. Ask the user if questions arise.

- [x] 5. Create platformio.ini
  - [x] 5.1 Create `platformio.ini` with shared settings and MissionCtrl environment
    - Define `[platformio]` section with `default_envs = missionctrl`
    - Define `[env]` section with: `platform = espressif32@6.5.0`, `framework = espidf`, `board_build.partitions = partitions.csv`, `build_flags = -std=gnu++20`, `build_unflags = -std=gnu++17 -std=gnu++11`
    - Define `[env:missionctrl]` with: `board = esp32-s3-devkitc-1`, `board_build.cmake_extra_args` setting `EXTRA_COMPONENT_DIRS` to bootloader_components and `EXCLUDE_COMPONENTS=BasicCtrl`, build_flags adding `-DCTRL_TYPE_MISSIONCTRL` and `-DLV_TICK_CUSTOM_SYS_TIME_EXPR=(esp_timer_get_time()/1000LL)`, `board_build.filesystem = spiffs`, `custom_spiffs_data_dir = spiffs_MissionCtrl`
    - _Requirements: 1.1, 1.2, 1.4, 1.5, 2.1, 2.3, 5.1, 5.2, 8.1_

  - [x] 5.2 Add Basic and hardware test environments to `platformio.ini`
    - Define `[env:basic]` with: `board = esp32-c3-devkitm-1`, `board_build.cmake_extra_args` setting `EXTRA_COMPONENT_DIRS` to bootloader_components and `EXCLUDE_COMPONENTS=MissionCtrl;LovyanGFX;JPEGDEC`, build_flags adding `-DCTRL_TYPE_BASIC`
    - Define `[env:missionctrl_hwtest]` extending `env:missionctrl` with additional `-DHWTEST` build flag
    - Define `[env:basic_hwtest]` extending `env:basic` with additional `-DHWTEST` build flag
    - _Requirements: 1.1, 1.3, 2.2, 2.4, 2.5, 3.3, 5.3, 9.1, 9.4_

- [x] 6. Update top-level CMakeLists.txt
  - [x] 6.1 Update the root `CMakeLists.txt` for PlatformIO compatibility
    - Simplify to minimal PlatformIO-compatible form: `cmake_minimum_required`, `include($ENV{IDF_PATH}/tools/cmake/project.cmake)`, `project(Perse-Ctrl)`
    - Remove conditional `CTRL_TYPE` logic, `SDKCONFIG` setting, and `add_compile_definitions` (now handled in platformio.ini)
    - Keep `CMAKE_CXX_STANDARD 20` setting
    - _Requirements: 1.4, 4.1, 4.2_

- [x] 7. Verify and create partitions.csv
  - [x] 7.1 Verify or create `partitions.csv` at project root
    - Ensure `partitions.csv` exists with correct entries: nvs (data/nvs, 0x6000), phy_init (data/phy, 0x1000), factory (app/factory, offset 0x10000, size 2000K), storage (data/spiffs, 1968K)
    - Verify the file is in the project root (where platformio.ini references it)
    - _Requirements: 7.1, 7.2, 7.3_

- [x] 8. SPIFFS configuration
  - [x] 8.1 Verify SPIFFS data directory and PlatformIO filesystem configuration
    - Confirm `spiffs_MissionCtrl/` directory exists and is non-empty
    - Verify `board_build.filesystem = spiffs` and `custom_spiffs_data_dir = spiffs_MissionCtrl` are set in the missionctrl environment (done in task 5.1)
    - Verify SPIFFS partition size in `partitions.csv` matches expected 1968 KB
    - _Requirements: 6.1, 6.2, 6.3, 6.4, 6.5_

- [x] 9. Checkpoint - Verify build configuration
  - Ensure platformio.ini parses correctly, partitions.csv is valid, and SPIFFS directory exists. Ask the user if questions arise.

- [x] 10. Documentation and cleanup
  - [x] 10.1 Update README.md with PlatformIO build instructions
    - Document build commands: `pio run -e missionctrl`, `pio run -e basic`, `pio run -e missionctrl_hwtest`, `pio run -e basic_hwtest`
    - Document upload commands: `pio run -e missionctrl -t upload`, `pio run -e basic -t upload`
    - Document the component-based architecture: explain MissionCtrl, BasicCtrl, and shared (main) components
    - Explain the `EXCLUDE_COMPONENTS` mechanism for conditional compilation
    - _Requirements: 9.4, 10.1, 10.2, 10.3, 10.4_

  - [x] 10.2 Add `.gitignore` entries for PlatformIO build artifacts
    - Add `.pio/` directory to `.gitignore` (PlatformIO build output)
    - Verify `sdkconfig.*.old` patterns are ignored
    - _Requirements: 1.1_

- [x] 11. Integration verification
  - [x] 11.1 Verify MissionCtrl build compiles successfully
    - Run `pio run -e missionctrl` and verify exit code 0
    - Confirm the MissionCtrl component is included and BasicCtrl is excluded in build output
    - Verify no unresolved symbols from LovyanGFX, JPEGDEC, Perse-Common, or GLM
    - _Requirements: 1.2, 3.1, 3.4, 5.1, 5.2, 5.7, 10.1_

  - [x] 11.2 Verify Basic build compiles successfully
    - Run `pio run -e basic` and verify exit code 0
    - Confirm BasicCtrl component is included and MissionCtrl, LovyanGFX, JPEGDEC are excluded in build output
    - Verify no unresolved symbols
    - _Requirements: 1.3, 3.2, 3.3, 5.3, 5.4, 5.7, 10.2_

  - [x] 11.3 Verify hardware test builds compile successfully
    - Run `pio run -e missionctrl_hwtest` and verify exit code 0 with HWTest.cpp as entry point
    - Run `pio run -e basic_hwtest` and verify exit code 0 with HWTest.cpp as entry point
    - _Requirements: 9.1, 9.2, 9.3_

  - [x] 11.4 Verify SPIFFS image generation for MissionCtrl
    - Confirm SPIFFS image artifact is produced for missionctrl build
    - Confirm no SPIFFS image is produced for basic build
    - _Requirements: 6.1, 6.4_

- [x] 12. Final checkpoint - Ensure all builds pass
  - Ensure all four environments build successfully (missionctrl, basic, missionctrl_hwtest, basic_hwtest), SPIFFS image is generated for MissionCtrl, and documentation is updated. Ask the user if questions arise.

- [x] 13. Unit testing support (native host tests)
  - [x] 13.1 Add `[env:native]` environment to `platformio.ini`
    - Add `platform = native` for host compilation
    - Add `test_framework = unity` for Unity test framework
    - Add `build_flags = -std=c++20` to match embedded environments
    - Add `test_build_src = true` to compile production sources alongside tests
    - Add `build_src_filter` limiting compiled sources to `+<main/src/Util/Hysteresis.cpp>` and `+<main/src/Util/Services.cpp>`
    - _Requirements: 13.1, 13.6_

  - [x] 13.2 Create `test/test_hysteresis/test_hysteresis.cpp`
    - Include Unity framework headers (`unity.h`) and `Hysteresis.h`
    - Test level stability within range: verify `update()` returns the same level for values within the current level's threshold boundaries (including margin)
    - Test transitions across threshold+margin: verify level changes when value exceeds the outer margin boundary
    - Test margin stickiness: verify a value crossing the raw threshold but remaining within margin does NOT trigger a transition
    - Test `reset()` correctness: verify `reset(val)` returns the level corresponding to the range containing `val`, independent of prior state
    - Test edge cases with exact threshold values: verify correct level assignment at boundary values
    - Test edge cases beyond min/max: verify values below minimum clamp to level 0 and values above maximum clamp to `LevelCount - 1`
    - Use Unity assertions (`TEST_ASSERT_EQUAL`, `TEST_ASSERT_EQUAL_INT`, etc.)
    - _Requirements: 13.4_

  - [x] 13.3 Create `test/test_service_locator/test_service_locator.cpp`
    - Include Unity framework headers (`unity.h`) and `Services.h`
    - Test set/get round-trip: verify that after `set(service, ptr)`, `get(service)` returns exactly `ptr`
    - Test nullptr for unregistered service: verify `get(service)` returns `nullptr` for a service never passed to `set()`
    - Test overwrite behavior: verify that calling `set(service, ptr2)` after `set(service, ptr1)` causes `get(service)` to return `ptr2`
    - Use Unity assertions (`TEST_ASSERT_EQUAL_PTR`, `TEST_ASSERT_NULL`, etc.)
    - _Requirements: 13.5_

  - [x] 13.4 Verify `pio test -e native` runs and passes
    - Run `pio test -e native` and verify exit code 0
    - Confirm both test suites (test_hysteresis and test_service_locator) are discovered and executed
    - Verify pass/fail results are reported for each test case
    - _Requirements: 13.3, 13.7_

- [x] 14. Final checkpoint - Ensure all builds and tests pass
  - Ensure all four embedded environments build successfully and `pio test -e native` passes. Ask the user if questions arise.

## Notes

- No Python extra scripts are needed — the component-based approach uses ESP-IDF's native `EXCLUDE_COMPONENTS` mechanism
- Each component declares its own dependencies via `REQUIRES` in its CMakeLists.txt
- Shared headers in `main/src/` are accessible to MissionCtrl and BasicCtrl because both declare `main` as a dependency
- The `bootloader_components/` directory is included via `EXTRA_COMPONENT_DIRS` in cmake_extra_args
- Tasks reference specific requirements for traceability
- Checkpoints ensure incremental validation of the migration
- Integration verification tasks (11.x) require PlatformIO to be installed and ESP-IDF toolchain available
- Native test tasks (13.x) depend on task 5 (platformio.ini creation) since the `[env:native]` section is added to that file
- Native tests only compile Hysteresis.cpp and Services.cpp — no ESP-IDF or FreeRTOS dependencies

## Task Dependency Graph

```json
{
  "waves": [
    { "id": 0, "tasks": ["1.1", "1.2"] },
    { "id": 1, "tasks": ["2.1", "2.2", "2.3", "2.4", "2.5", "2.6"] },
    { "id": 2, "tasks": ["3.1"] },
    { "id": 3, "tasks": ["5.1", "6.1", "7.1"] },
    { "id": 4, "tasks": ["5.2", "8.1"] },
    { "id": 5, "tasks": ["10.1", "10.2", "13.1"] },
    { "id": 6, "tasks": ["11.1", "11.2", "11.3", "11.4", "13.2", "13.3"] },
    { "id": 7, "tasks": ["13.4"] }
  ]
}
```
