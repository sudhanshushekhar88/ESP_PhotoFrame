# PiFrame Photo Frame — Waveshare ESP32-P4 10.1-inch

Minimal ESP-IDF firmware for Waveshare ESP32-P4-WIFI6-Touch-LCD-X 10.1-inch: initialize the JD9365 MIPI-DSI display in landscape, store photos on the TF card, upload them through a phone/laptop Wi-Fi portal, and run a slideshow.

## Scope
- Photos are scanned from the onboard TF card first, with USB OTG as a slideshow fallback. The TF mount now reuses the SDMMC controller initialized by ESP-Hosted. The fully seated card still times out during SD initialization; the latest boot's PSRAM mempool setting avoided the previous Hosted RX allocation panic during capture. See [BUILD_STATUS.md](BUILD_STATUS.md).
- Slideshow interval from `CONFIG_DPF_PHOTO_SLIDE_MS`
- A phone/laptop web portal at `http://192.168.4.1` supports Wi-Fi setup and photo uploads over the frame's protected hotspot
- Current local weather is shown after Wi-Fi connects. The frame sends its public IP to IPWho.is for an approximate location, then requests weather from Open-Meteo; Internet access is required.
- PCM 16-bit `.wav` music is played from `/Music` or `/usb0/Music` through the onboard ES8311 speaker codec.
- IR, fan, TMP102, cloud, and UPS functionality remain outside the current implementation scope.
- The scanner accepts case-insensitive `.jpg`, `.jpeg`, and `.png` extensions. The decoder supports baseline JPEG and PNG; progressive JPEG is not supported.
- PSRAM is enabled for large image-decoding buffers, and FAT long filenames are enabled up to 255 characters.

## Preparing photos for reliable decoding

The photo decoder accepts baseline (non-progressive) JPEG and PNG. Photos copied directly from a phone or camera may contain large metadata blocks or use an unsupported JPEG encoding. Prepare originals on the PC before copying them to the TF card:

```powershell
python -m pip install Pillow
python tools\prepare_photos.py "C:\PhotoSource" "E:\Photos"
```

Copy the generated `.jpg` files and matching `.json` sidecars from `E:\Photos` into the TF card's `Photos\` folder. The preparation tool normalizes orientation, fits images to 1280x800 without cropping, strips image metadata from the rendered JPEG, and writes baseline JPEG output. Keep the original photos elsewhere.

## Serial photo transfer from Windows (COM3)

The firmware branch includes a serial receiver that writes files directly to the onboard TF card at `/sdcard/Photos`. The Windows client is `tools/serial_photo_transfer.py`. This avoids needing a TF-card reader or a Windows drive letter.

1. Build and flash the firmware with the serial receiver enabled. The receiver starts only after the TF card mounts successfully.
2. Install the Windows client dependency:
   ```powershell
   py -m pip install pyserial
   ```
3. Close ESP-IDF monitor or any other program holding COM3.
4. Transfer a prepared folder or individual image(s):
   ```powershell
   py tools\serial_photo_transfer.py --port COM3 "C:\PhotoExport"
   ```
   Default UART is 115200 baud. The client includes JPG/JPEG/PNG files and JSON sidecars in a selected folder.
5. Keep the frame powered and do not reset/disconnect during transfer. Files are written to a temporary file first; CRC32 is checked before the destination is replaced. The firmware rescans the slideshow after a completed image transfer.

The protocol limits a single file to 16 MiB and accepts flat basenames with JPG/JPEG/PNG/JSON extensions. A file with the same basename on the TF card is replaced only after transfer integrity passes. UART0 console log output may be interleaved with ACK bytes; the client filters for ACK/NAK. COM3 is exclusive during transfer and cannot be used by the serial monitor at the same time.

## USB ports
- **USB TO UART Type-C:** Connect this port to the computer for firmware flashing and serial monitor.
- **Separate USB OTG Type-C:** This is the USB host port for a flash drive. Use a USB-C OTG-to-USB-A adapter.
- USB-UART is for flashing only; it is not a storage connection. USB OTG remains a slideshow fallback, while Wi-Fi uploads target the TF card only.
- The TF-card is the upload destination. On its first successful mount, firmware formats it once (erasing existing files), records the attempt in NVS, and creates `Photos/`. Subsequent boots do not format it again.
- Formatting is deliberately skipped when the card cannot mount. In that case the portal reports that no TF storage is available; it does not silently upload to USB. USB slideshow fallback still expects FAT16/FAT32 media.

For USB slideshow fallback, put photos under:
```
USB/
└── Photos/
    ├── IMG_0001.jpg
    └── IMG_0002.jpg
```
The scanner also checks `DCIM/` and the media root. Files are read directly from the selected storage, not copied into ESP flash. If both are present, the TF card is preferred for the slideshow.

## Startup and power off

The frame starts the slideshow automatically when power is applied. The **POWER OFF** touch button in the bottom-right corner stops the slideshow, turns off the display backlight, and puts the ESP32-P4 into deep sleep. The board must be power-cycled or reset to start again. Deep sleep does not physically disconnect an external battery or charger; a hardware power-latch is required for a true zero-power cutoff.

On startup, scan the displayed QR code with a phone, join the protected `PhotoFrame-...` network, and open `http://192.168.4.1`. Upload JPG/JPEG/PNG files to the TF card's `Photos/` folder, or enter home Wi-Fi credentials. The frame saves credentials after connecting and keeps its protected upload hotspot available. The display shows the hotspot credentials and upload URL. The Waveshare board's ESP32-C6 co-processor firmware is expected to be factory-provisioned for ESP-Hosted; do not replace it with unrelated firmware.

Connecting a USB drive while the frame is running automatically mounts it, rescans the photos, and starts displaying them. ESP-Hosted and the TF socket use different slots of the P4's single SDMMC controller; the TF mount path reuses that controller and keeps the hosted-Wi-Fi slot active. The latest boot still cannot initialize the seated card, so photo uploads and rendering remain unverified. USB is currently a slideshow fallback only.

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

Hardware/product page: https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X
ESP-IDF setup guide: https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X/Development-Environment-Setup-IDF/
Official examples: https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-X

## Build status
The current ESP-IDF build and deployment status is tracked in [BUILD_STATUS.md](BUILD_STATUS.md). Windows build, flash, boot verification, and remaining media-test steps are in [docs/BUILD_HANDOFF.md](docs/BUILD_HANDOFF.md).
