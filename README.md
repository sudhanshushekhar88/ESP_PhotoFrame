# ESP PhotoFrame

A standalone digital photo frame for the **Waveshare ESP32-P4-WIFI6-Touch-LCD-X 10.1-inch** development board. The firmware uses ESP-IDF, LVGL, the integrated MIPI-DSI touchscreen, USB mass storage and the onboard microSD interface.

> **Status:** Source-level bring-up candidate. The repository validation report says ESP-IDF compilation and physical hardware testing have not yet been completed. See [Build and validation status](#build-and-validation-status).

## Contents

- [Overview](#overview)
- [Hardware and software](#hardware-and-software)
- [Implemented capabilities](#implemented-capabilities)
- [Storage and photo preparation](#storage-and-photo-preparation)
- [USB port identification](#usb-port-identification)
- [Build and flash on macOS](#build-and-flash-on-macos)
- [Configuration](#configuration)
- [Project layout](#project-layout)
- [External wiring](#external-wiring)
- [Operational notes and limitations](#operational-notes-and-limitations)
- [Build and validation status](#build-and-validation-status)
- [References](#references)

## Overview

ESP PhotoFrame runs directly on the ESP32-P4 board. Photos are read from removable storage and displayed by the firmware; images are not copied into the ESP32 application partition. The firmware supports the onboard microSD slot and a USB mass-storage drive connected to the USB OTG host port. It scans for supported image extensions, indexes the discovered paths, and advances through the slideshow at a configurable interval.

## Hardware and software

| Item | Project target |
|---|---|
| Controller | Waveshare ESP32-P4-WIFI6-Touch-LCD-X |
| Display | Integrated 10.1-inch MIPI-DSI touchscreen |
| UI framework | LVGL 9.5 |
| Firmware framework | ESP-IDF 6.0.2 series |
| Removable storage | USB mass-storage flash drive |
| Secondary storage | Onboard microSD / TF card |
| USB filesystem | FAT16/FAT32 via configured USB MSC/VFS path; FAT32 recommended |
| Build system | CMake + ESP-IDF `idf.py` |

Use the exact Waveshare board revision supported by the board support package. Other ESP32-P4 display boards may use different display, touch, USB or expansion-header wiring.

## Implemented capabilities

The following capabilities are present in repository source. Their end-to-end operation still requires a successful firmware build and testing on the target board.

- **Photo slideshow:** Scans removable storage and advances through discovered images. The default interval is 15 seconds and is configurable.
- **USB mass storage:** Mounts a connected USB storage device at `/usb0`; insertion and removal events trigger a storage refresh.
- **microSD fallback:** Attempts to mount the onboard TF/microSD card at boot. USB is checked before microSD when resolving the photo root.
- **Photo discovery:** Checks `Photos/`, then `DCIM/`, then the storage root. Nested folders are scanned to a bounded depth.
- **Photo metadata overlay:** Displays the filename and optional location/capture date from a matching JSON sidecar.
- **Crossfade transition:** Uses two image widgets and LVGL opacity animations to transition between photos.
- **Weather and clock UI:** The screen includes city, temperature, condition and clock fields. Wi-Fi credentials are configurable; actual network/weather operation depends on the runtime implementation and successful device configuration.
- **Fan status and temperature control:** Includes TMP102 temperature input and fan-control configuration. The documented thresholds are ON at 45 °C and OFF at 40 °C; sensor failure is configured to keep the fan on.
- **Infrared controls:** NEC command values for playback, next/previous photo, volume, display and soundtrack-theme controls are configurable through `menuconfig`.
- **Touch power-off:** The POWER OFF button requests display backlight shutdown and ESP32 deep sleep.

This is a source-level feature inventory, not a claim that each capability has passed an end-to-end device test.

## Storage and photo preparation

### USB flash drive

Format the drive as FAT32 for the recommended setup. Create a `Photos` directory:

```text
USB drive/
└── Photos/
    ├── IMG_0001.jpg
    ├── IMG_0001.json
    ├── IMG_0002.jpg
    └── IMG_0002.json
```

The scanner also checks `DCIM/`; when neither preferred folder exists, it scans the storage root. Subdirectories are scanned up to the firmware's configured depth. The current photo index is limited to **512 files**.

Image extensions recognised by the scanner:

- `.jpg` and `.jpeg`
- `.png`
- `.qoi`
- `.sjpg` and `.spng`

An extension being recognised does not guarantee that its decoder is enabled. Use ordinary baseline JPEG files for initial bring-up.

### JSON sidecar metadata

For `IMG_0001.jpg`, the firmware looks for a sibling file named `IMG_0001.json`. The current reader recognises these fields:

```json
{
  "location": "Dehradun, India",
  "date_taken": "2026-12-01 16:45:00",
  "latitude": 30.3165,
  "longitude": 78.0322
}
```

`location` and `date_taken` are optional strings. `latitude` and `longitude` are optional numeric GPS coordinates; when no location string is present, coordinates can be shown. Missing metadata is replaced with fallback text. The current implementation reads JSON sidecars and should not be described as a general-purpose EXIF parser.

### Prepare photos on a computer

The repository includes `tools/prepare_photos.py`. Inspect its available options before running it:

```bash
python3 tools/prepare_photos.py --help
```

The validation report records a sample conversion to 1280 × 800 baseline JPEG with JSON sidecars. Use the script's actual help output for command syntax rather than assuming options.

### Music files

The storage manager also checks for a `Music/` directory. Playback depends on the audio/control implementation, the board audio hardware and device testing. Music is not required for photo slideshow operation.

## USB port identification

Use the correct connector; the board exposes separate USB-C connections:

| Connector | Purpose |
|---|---|
| **USB TO UART Type-C** | Connect the Mac for firmware flashing and serial monitoring. |
| **USB OTG Type-C** | USB host connection for the photo drive. Use a USB-C OTG-to-USB-A female adapter for a USB-A drive. |

A Mac connected to USB-UART is not automatically mounted as photo storage. Connect the removable drive to the OTG host port. Use a powered USB hub if the drive requires more current than the OTG port can supply.

## Build and flash on macOS

### 1. Install and export ESP-IDF

Install ESP-IDF **6.0.2** and the ESP32-P4 toolchain using Espressif's official installation process. From the repository directory, export the environment (adjust the path if needed):

```bash
. "$HOME/esp/esp-idf/export.sh"
idf.py --version
```

The component manifest declares the LVGL, Waveshare board support, image decoder and USB MSC host dependencies. ESP-IDF's component manager resolves them during the build.

### 2. Set target and configure

```bash
idf.py set-target esp32p4
idf.py menuconfig
```

Configure the slideshow interval, Wi-Fi credentials where used, and NEC command values. Do not commit a generated `sdkconfig` containing private Wi-Fi credentials.

### 3. Build

```bash
idf.py build
```

A successful build should produce application and bootloader binaries under `build/`. Compilation alone does not validate the display, touch controller, storage or external peripherals on the physical board.

### 4. Identify serial port

Connect the Mac to **USB TO UART** and list serial devices:

```bash
ls /dev/cu.*
```

Use the device corresponding to the board; its name varies by Mac, adapter and board revision.

### 5. Flash and monitor

Replace the example port with the actual device:

```bash
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

Exit the serial monitor with `Ctrl+]`. Keep the photo drive on the separate USB OTG host connector.

## Configuration

Defaults are in `sdkconfig.defaults`; project-level options are declared in `main/Kconfig.projbuild`.

| Setting | Purpose | Default / constraint |
|---|---|---|
| `CONFIG_DPF_SLIDE_INTERVAL_SEC` | Slideshow interval | 15 seconds; range 5–600 |
| `CONFIG_DPF_WIFI_SSID` | Wi-Fi network name | Empty |
| `CONFIG_DPF_WIFI_PASSWORD` | Wi-Fi password | Empty; local `sdkconfig` |
| `CONFIG_DPF_IR_PLAY_PAUSE` | NEC play/pause | `0x44` |
| `CONFIG_DPF_IR_NEXT` | NEC next photo | `0x40` |
| `CONFIG_DPF_IR_PREVIOUS` | NEC previous photo | `0x43` |
| `CONFIG_DPF_IR_VOLUME_UP` | NEC volume up | `0x15` |
| `CONFIG_DPF_IR_VOLUME_DOWN` | NEC volume down | `0x07` |
| `CONFIG_DPF_IR_MUTE` | NEC mute | `0x09` |
| `CONFIG_DPF_IR_DISPLAY` | NEC display sleep/wake | `0x16` |
| `CONFIG_DPF_IR_THEME_NEXT` | NEC next soundtrack theme | `0x19` |

Use `idf.py menuconfig` to change these options. Treat generated `sdkconfig` as a local build configuration, not a replacement for the checked-in defaults.

## Project layout

```text
ESP_PhotoFrame/
├── CMakeLists.txt
├── sdkconfig.defaults
├── partitions.csv
├── main/
│   ├── CMakeLists.txt
│   ├── Kconfig.projbuild
│   ├── idf_component.yml
│   ├── dpf_config.h
│   ├── main.c
│   ├── ui.c / ui.h
│   ├── photo_mgr.c / photo_mgr.h
│   ├── storage_mgr.c / storage_mgr.h
│   ├── lv_fs_storage.c / lv_fs_storage.h
│   └── control.c / control.h
├── docs/WIRING.md
├── tools/prepare_photos.py
├── BUILD_STATUS.md
└── VALIDATION_REPORT.md
```

| Module | Responsibility |
|---|---|
| `main.c` | Application entry point and subsystem startup |
| `ui.c` | LVGL screen, photo display, overlays and touch UI |
| `storage_mgr.c` | USB MSC host, USB mount and microSD availability |
| `photo_mgr.c` | Photo discovery, indexing, ordering and sidecar metadata |
| `lv_fs_storage.c` | LVGL filesystem integration for image file access |
| `control.c` | Application control and peripheral coordination |
| `dpf_config.h` | Project constants and external GPIO assignments |
| `tools/prepare_photos.py` | Host-side photo preparation utility |

## External wiring

The board already integrates the ESP32-P4, display, touch controller, microSD interface and audio circuitry. The external wiring guide covers the optional fan, TMP102 temperature sensor and IR receiver.

| Function | ESP32-P4 GPIO | Expansion-header pin |
|---|---:|---:|
| Fan MOSFET gate | GPIO48 | 1 |
| IR receiver output | GPIO47 | 3 |
| TMP102 SDA | GPIO46 | 5 |
| TMP102 SCL | GPIO52 | 4 |

**Verify the pinout and silkscreen for your exact board revision before wiring.** Expansion-header numbering is board-specific. Drive the fan through a suitable MOSFET; never connect it directly to an ESP32 GPIO.

See [docs/WIRING.md](docs/WIRING.md) for wiring diagrams, sensor supply, fan-driver guidance, IR receiver setup, speaker notes and battery/UPS cautions.

## Operational notes and limitations

- **USB filesystem:** FAT32 is recommended. Do not assume exFAT or NTFS support.
- **USB device count:** The current storage manager is designed for one USB mass-storage device at a time.
- **Photo count and paths:** The index is limited to 512 images; paths are bounded by the configured path length.
- **Image decoding:** The scanner recognises several file extensions, but actual decoding depends on configured decoder components. Start with baseline JPEG.
- **Storage priority:** USB is checked before microSD when resolving the photo root. Keep the preferred photo collection on USB when both media are present.
- **Hot-plug:** USB insertion/removal is handled by the USB event worker and triggers a storage refresh; verify with the actual drive and board.
- **Power-off:** The touchscreen action enters ESP32 deep sleep and turns off the display backlight. It is not a physical battery disconnect. Zero-power shutdown requires a separate hardware power-latch.
- **Battery/UPS:** Application firmware does not manage charging or the UPS power path. Do not connect a 2S/2S2P pack to the board battery connector without checking the exact schematic and input-voltage requirements.
- **Fan power:** Use a correctly rated regulated 5 V rail and common ground for the external fan driver. Do not assume an expansion-header power pin can support the fan plus the board.
- **Wi-Fi/weather:** Wi-Fi credentials and weather UI fields exist in source/configuration. Actual service availability depends on runtime implementation and network access; weather is not an offline capability.

## Build and validation status

The current [BUILD_STATUS.md](BUILD_STATUS.md) and [VALIDATION_REPORT.md](VALIDATION_REPORT.md) identify this as a source-level bring-up candidate:

| Validation item | Recorded status |
|---|---|
| Photo preparation script syntax | PASS |
| Sample photo conversion and JSON sidecars | PASS |
| Audio asset checks recorded in validation report | PASS |
| TMP102 conversion test vectors | PASS |
| Component manifest YAML parsing | PASS |
| Partition layout check | PASS |
| ZIP archive integrity check | PASS |
| ESP-IDF firmware compilation | BLOCKED — toolchain unavailable in validation environment |
| Physical board / peripheral test | NOT RUN |

Host-side checks do not establish that the firmware compiles or that the physical device works. After building with the target ESP-IDF toolchain, update the validation report with actual build output and hardware test results.

## References

- [Waveshare ESP32-P4-WIFI6-Touch-LCD-X documentation](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X)
- [Waveshare ESP-IDF development environment setup](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X/Development-Environment-Setup-IDF/)
- [Waveshare official board examples](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-X)
- [ESP-IDF programming guide for ESP32-P4](https://docs.espressif.com/projects/esp-idf/en/stable/esp32p4/index.html)

---

Maintained by [Sudhanshu Shekhar](https://github.com/sudhanshushekhar88).
