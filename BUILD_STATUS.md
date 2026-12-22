# Build status — simple USB photo frame

## Current environment

- The current 2,095,008-byte (`0x1ff7a0`) firmware builds on stock ESP-IDF 6.0.2 and was flashed to COM3 with esptool hash verification. TF slot 0 uses the P4 default pin map and Espressif's shared-host init/deinit callbacks.
- The second-controller `ESP_ERR_NOT_FOUND` is resolved. The 2026-12-22 boot initialized the card and mounted FAT successfully. The one-time formatter then ran and created `/sdcard/Photos`.
- The first successful mount exposed a separate app bug: the NVS state key `tf_format_attempted` exceeded ESP-IDF's 15-character key limit, preventing the format from starting. It was shortened to `tf_fmt_state`, rebuilt, and flashed. The successful boot log confirms the format completed and the mount is ready.
- A separate read-only Waveshare SDMMC probe, corrected to Slot 0 and run without ESP-Hosted, also timed out at `send_op_cond`. Its pull-up diagnostic reported CLK/CMD/D0-D3 release times of 2284/126/126/265/273/258 cycles; enabling weak internal pull-ups gave 127-135 cycles. The card and slot power/signals still need a physical check.
- The authorized one-time formatter completed after the successful mount. `/sdcard/Photos` is ready; it indexed zero images because no files were uploaded during this deployment check. Photo rendering is still unverified.
- The TF-card firmware path formats only after a successful SD mount, persists the attempt in NVS before formatting, and refuses to repeat an interrupted/failed format.

- ESP-IDF 6.0.2 and the ESP32-P4 toolchain are installed on Windows through Espressif's Installation Manager.
- The repository is at `D:\Code base\ESP_PhotoFrame`; Ninja fails from this path because it contains a space. A local clone at `C:\piframe-build-src` is used for building.
- An initial compile identified that ESP-IDF 6 removed its built-in JSON component. The firmware now declares the managed `espressif/cjson` dependency and lists `cjson` as a private component requirement.
- Build **PASS** using ESP-IDF 6.0.2 from the no-space clone. The latest image is `C:\piframe-build-src\build\digital_photo_frame_v3.bin` (2,095,008 bytes; 80% of the 10 MiB app partition remains free).
- 2026-12-19 redeployment: `idf.py build` passed from the synced build clone. Flashed to COM3 (USB-Enhanced-SERIAL CH343); esptool verified bootloader, partition table, and application hashes.
- Live boot confirms display/touch startup, USB host and MSC client startup, Wi-Fi connection, slideshow task startup, and weather task startup. Slideshow and weather stacks now use PSRAM with internal-RAM fallback.
- Latest live check (2026-12-19): with the drive present during boot, the `EXT_PORT` driver and `USB_MSC` handler initialized. After a live unplug/replug on the separate OTG Type-C port, no USB attach/enumeration, MSC connect, or mount event appeared. The firmware therefore does not currently see the pendrive; filesystem and decoder code have not yet been exercised. This does not identify whether the cause is the adapter, drive, VBUS/power, or OTG hardware.
- Post-redeployment boot on 2026-12-19 confirmed 32 MiB PSRAM, display/touch, USB host and MSC startup, and Wi-Fi connection without a reboot loop. No USB device event appeared during the boot capture.
- Latest shared-controller boot (2026-12-22): display, touch, hosted Wi-Fi setup and hotspot start. The card mounted, formatting completed, and `/sdcard/Photos` was created. The scanner reports zero photos because no images were uploaded. The station connected and no RX-buffer panic appeared.
- SD follow-up: Espressif recommends 10 kOhm external pull-ups on Slot 0 CLK, CMD, and D0-D3. Waveshare's read-only probe found each line released high, but the card still did not answer. Check the TF slot's VDD and GPIO45 power control, then verify the board slot with another known-good card if available.
- USB PHY/power check: ESP-IDF 6.0.2 defaults the host peripheral map to controller 0; on ESP32-P4 that controller is the High-Speed UTMI PHY. The BSP calls `usb_host_install()` with PHY setup enabled, so no separate menuconfig PHY selection is needed. The BSP host-start function does not toggle a VBUS GPIO or I2C expander; its power-mode/current arguments are unused on this board. The user reports 0 V/no output at the OTG port while powering through a PC USB port. The PCB revision and VBUS switch circuit must be confirmed before adding any board-specific GPIO control.
- The photo scanner now searches the mounted volume recursively, so an empty `Photos/` folder cannot hide images in `DCIM/` or elsewhere. Rendering remains unverified because no volume mounted.
- The latest flashed firmware has a mounted TF destination at `/sdcard/Photos`. The upload portal deliberately does not fall back to USB.
- The scanner and decoder handle case-insensitive `.jpg`, `.jpeg`, and `.png` extensions. A physical photo-rendering test still requires mounted media.
- Weather task starts, but HTTPS remains unverified: the geolocation request currently fails certificate-root verification.

## Deployment

For a repeat flash, connect the board's **USB TO UART** Type-C port and use the COM port Windows assigns (COM3 at the verified flash). The separate USB OTG port is for photo storage, not programming. Build and flash from `C:\piframe-build-src` because the repository path contains a space.

For USB diagnosis, leave the serial monitor on USB TO UART and unplug/reconnect a FAT16/FAT32 flash drive on the separate OTG port. A working connection should log `USB mass-storage device detected`, a VID:PID/capacity line, and `USB mass-storage mounted at /usb0`. If no `USBH`/`ENUM` attach trace appears, check OTG adapter, VBUS/power, and the drive; USB TO UART is not the storage port.

## Hardware reference

Waveshare product page: https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X
