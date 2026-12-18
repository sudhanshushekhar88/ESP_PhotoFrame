# PiFrame Simple USB Photo Frame — Waveshare ESP32-P4 10.1-inch

Minimal ESP-IDF firmware for Waveshare ESP32-P4-WIFI6-Touch-LCD-X 10.1-inch: initialize the JD9365 MIPI-DSI display in landscape, mount a USB flash drive via the board's USB-C OTG host port, scan image files, and run a slideshow.

## Scope
- Photos are read directly from either the onboard microSD card or a USB flash drive
- Slideshow interval from `CONFIG_DPF_PHOTO_SLIDE_MS`
- No Wi-Fi, weather, audio/music, IR, fan, TMP102, cloud or UPS functionality
- Baseline JPEG is recommended for the initial test; scanner also recognizes PNG/QOI extensions, decoder support depends on configured decoder.

## USB ports
- **USB TO UART Type-C:** Connect this port to the Mac for firmware flashing and serial monitor.
- **Separate USB OTG Type-C:** This is the USB host port for a flash drive. Use a USB-C OTG-to-USB-A adapter.
- The Mac connected to USB-UART does not function as the photo drive. Photos must be on a flash drive attached to the OTG port.

Format the flash drive FAT32 and put photos under:
```
USB/
└── Photos/
    ├── IMG_0001.jpg
    └── IMG_0002.jpg
```
The scanner also checks `DCIM/` and the media root. Files are read directly from the selected storage, not copied into ESP flash. If both are present, USB is preferred.

## Startup and power off

The frame starts the slideshow automatically when power is applied. The **POWER OFF** touch button in the bottom-right corner stops the slideshow, turns off the display backlight, and puts the ESP32-P4 into deep sleep. The board must be power-cycled or reset to start again. Deep sleep does not physically disconnect an external battery or charger; a hardware power-latch is required for a true zero-power cutoff.

Connecting a USB drive while the frame is running automatically mounts it, rescans the photos, and starts displaying them. A microSD card is scanned at boot and remains the fallback source when no USB drive is connected.

## Build and flash on macOS
Install ESP-IDF 6.0.2 and its ESP32-P4 toolchain, then from this project directory:
```bash
. "$HOME/esp/esp-idf/export.sh"
idf.py set-target esp32p4
idf.py build
ls /dev/cu.*
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```
Replace the port with the actual Mac serial device. Stop monitor with `Ctrl+]`.

Board guide: https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X/Development-Environment-Setup-IDF/
Official examples: https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-X

## Build status
This source was prepared in the assistant workspace, but no ESP-IDF compile or flash was performed because `idf.py` and the Mac's USB serial device are not available here. Build/flash success must be verified on the Mac.
