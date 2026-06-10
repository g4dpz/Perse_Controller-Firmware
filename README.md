# Mission Control Firmware

## Building with PlatformIO

This project uses [PlatformIO](https://platformio.org/) with the ESP-IDF framework.

### Prerequisites

- PlatformIO Core (CLI) or PlatformIO IDE
- Git submodules initialized: `git submodule update --init --recursive`

### Build Commands

| Command | Description |
|---------|-------------|
| `pio run -e missionctrl` | Build MissionCtrl firmware (ESP32-S3) |
| `pio run -e basic` | Build Basic controller firmware (ESP32-C3) |
| `pio run -e missionctrl_hwtest` | Build MissionCtrl hardware test |
| `pio run -e basic_hwtest` | Build Basic hardware test |
| `pio test -e native` | Run unit tests on host machine |

### Flash Commands

| Command | Description |
|---------|-------------|
| `pio run -e missionctrl -t upload` | Flash MissionCtrl firmware + SPIFFS |
| `pio run -e basic -t upload` | Flash Basic firmware |
| `pio run -e missionctrl -t uploadfs` | Flash only SPIFFS image |

Replace the default port with `--upload-port <PORT>` if needed (e.g., `/dev/ttyACM0` or `COM6`).

### Architecture

The firmware uses a component-based architecture with conditional compilation:

```
components/
├── MissionCtrl/    # ESP32-S3 specific: display, UI, encoders, joystick, camera feed
├── BasicCtrl/      # ESP32-C3 specific: state machine, basic drive/pair states
├── LovyanGFX/      # Display driver (MissionCtrl only)
├── JPEGDEC/        # JPEG decoder for camera feed (MissionCtrl only)
└── Perse-Common/   # Shared protocol definitions (both targets)
main/               # Shared code: peripherals, services, utilities, common devices
```

Each PlatformIO environment uses `EXCLUDE_COMPONENTS` to include only the relevant components:
- **missionctrl**: Includes MissionCtrl, LovyanGFX, JPEGDEC. Excludes BasicCtrl.
- **basic**: Includes BasicCtrl. Excludes MissionCtrl, LovyanGFX, JPEGDEC.

### Build Mode Selection

The `_hwtest` environments compile `examples/HWTest.cpp` as the entry point instead of `main/main.cpp`, for production hardware validation via a test jig.

## Legacy Build (ESP-IDF native)

If you prefer to build directly with ESP-IDF (v5.1.1):

```bash
idf.py build
idf.py -p <PORT> flash
```

## Restoring Stock Firmware

Download the prebuilt binary from the [releases page](https://github.com/CircuitMess/Perse_Controller-Firmware/releases) and flash:

```shell
esptool -c esp32s3 -b 921600 -p <PORT> write_flash 0 MissionControl-Firmware.bin
```

Or use [CircuitBlocks](https://code.circuitmess.com/) and click "Restore Firmware".

**Note:** This repository also contains code for the Basic controller version, but it's not designed to be reprogrammable.
