# ESP32-P4 Photo Frame Build and Deployment Handoff

This note captures the current build/deployment state and the exact next steps for another agent or operator. It is specific to the current Windows workspace.

## Project and target

- Repository: `D:\Code base\ESP_PhotoFrame`
- Firmware project name: `digital_photo_frame_v3`
- Target: ESP32-P4
- Board described by the project: Waveshare ESP32-P4-WIFI6-Touch-LCD-X 10.1-inch
- Hardware/product reference: https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X
- Required ESP-IDF range: `>=6.0.2,<6.1.0`; this session installed ESP-IDF `v6.0.2`.
- USB-to-UART is the board's programming/serial connection. The separate USB OTG port is for the photo-storage drive and is not the flashing port.
- Project build and flash instructions are also in `README.md`.

## Work completed

1. Confirmed the repository was clean before the build attempt.
2. Installed Espressif's official ESP-IDF Installation Manager CLI (`eim` 0.23.4) using WinGet.
3. Installed ESP-IDF `v6.0.2` and ESP32-P4 toolchain under:
   - IDF: `C:\esp\v6.0.2\esp-idf`
   - Tools: `C:\Espressif\tools`
   - Python environment: `C:\Espressif\tools\python\v6.0.2\venv`
4. IDF dependency resolution completed successfully for the Waveshare board component, LVGL 9.5.0, and USB MSC 1.3.1.
5. A build launched from the original workspace failed in Ninja with:
   `ninja: error: 'D:/Code', needed by 'esp-idf/esp_system/ld/sections.ld', missing and no known rule to make it`
   The cause is the space in the repository path (`D:\Code base`). A temporary `subst` drive did not help because ESP-IDF/CMake resolved it back to the original path.
6. To avoid moving the user's checkout, a local clone at the same base revision (`2fbf6f7`) was created at `C:\piframe-build-src`, a path without spaces.
7. The first compile in that clone failed at `main/photo_mgr.c` because ESP-IDF 6 removed its built-in `json` component and `cJSON.h` was unavailable. The [ESP-IDF 6.0 migration guide](https://docs.espressif.com/projects/esp-idf/en/v6.0/esp32p4/migration-guides/release-6.x/6.0/protocols.html) directs users to `espressif/cjson`.
8. Fixed the missing dependency in the original repository and mirrored the same changes to the build clone:
   - `main/idf_component.yml`: added `espressif/cjson: "^1.7.19"`.
   - `main/CMakeLists.txt`: added `PRIV_REQUIRES cjson`.
9. A second build using those changes completed successfully. The application image fits the configured partition.
10. Added startup Wi-Fi onboarding using the Waveshare board's ESP32-C6 ESP-Hosted co-processor: a temporary protected setup hotspot, LVGL QR code, local credential webpage, NVS persistence after successful connection, and connected status on-screen.
11. Added local-weather retrieval using SNTP, IPWho.is approximate geolocation, and Open-Meteo current conditions. Removed the owner/GitHub attribution panel.
12. Fixed a boot loop: starting Wi-Fi provisioning before USB host exhausted internal RAM, causing `bsp_usb_host_start()` to panic with `ESP_ERR_NO_MEM`. Storage/USB host now starts before Wi-Fi and remains ready.
13. Configured mbedTLS to use ESP-IDF's default allocator so large TLS allocations can use PSRAM. Weather now reaches certificate verification, but the geolocation endpoint's root is not trusted by the current bundle.
14. Photo scanning is case-insensitive for supported extensions; the UI lowercases extensions before calling the case-sensitive image decoder.
15. Added the Wi-Fi photo upload portal at `http://192.168.4.1`, persistent hotspot access after home-Wi-Fi setup, TF-first slideshow scanning, and a one-time NVS-guarded TF format/`Photos/` directory setup.
16. Built and flashed this update on 2026-12-19. The display/touch and hotspot booted, but the SD mount returned `ESP_ERR_NOT_FOUND`, so formatting, uploads, and photo rendering were not exercised. No files from `D:\test` were copied.

## Current build state

- Build command:
  ```powershell
  Set-Location 'C:\piframe-build-src'
  $eim = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Espressif.EIM-CLI_Microsoft.Winget.Source_8wekyb3d8bbwe\eim.exe"
  & $eim run 'idf.py build' v6.0.2
  ```
- The first build's compiler output showed the missing `cJSON.h` error above; it did not produce the application image.
- First-build output is at:
  `C:\Users\sudha\AppData\Local\Temp\1797612815630-copilot-tool-output-9012-560d74b8-b156-4744-9d48-b1c3cffebc5c.txt`
- The second build completed with exit code 0. Captured output is at:
  `C:\Users\sudha\AppData\Local\Temp\1797613240899-copilot-tool-output-9012-88199e99-bc77-41b6-b64b-e517af86025b.txt`
- Earlier app image from the initial build: 2,095,200 bytes (`0x1ff860`). The latest verified image is 2,095,008 bytes (`0x1ff7a0`), flashed and hash-verified on stock ESP-IDF 6.0.2 as recorded below. The configured factory app partition is 10 MiB; build output reports 80% free.
- `sdkconfig.defaults` selects `CONFIG_MBEDTLS_DEFAULT_MEM_ALLOC=y`; the 32 MiB PSRAM is available to the default allocator for larger TLS allocations.
- Re-run a build from `C:\piframe-build-src` with the command below after source changes; do not build the original spaced path:
  ```powershell
  Set-Location 'C:\piframe-build-src'
  $eim = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Espressif.EIM-CLI_Microsoft.Winget.Source_8wekyb3d8bbwe\eim.exe"
  & $eim run 'idf.py build' v6.0.2
  ```
- The clone contains the same two cJSON dependency fixes as the original repository. If any further firmware source changes are made in the original repository, mirror them to the clone or recreate it before building.

## Deployment and boot verification

- The board enumerated as `USB-Enhanced-SERIAL CH343 (COM3)`, hardware ID `USB\VID_1A86&PID_55D3`.
- The 2026-12-19 `idf.py -p COM3 flash` completed successfully for bootloader, partition table, and app. esptool verified the hash of each written image and reset the board via RTS.
- Chip identified as ESP32-P4 revision v3.2.
- Post-flash serial boot confirms 32 MiB PSRAM initialized, LCD ID `93 65 04` detected, display initialized at 1280x800, touch controller found, UI started, and USB host/MSC handler ready. Wi-Fi connected and there was no repeated USB-host `ESP_ERR_NO_MEM` panic. No OTG device attach or mount appeared during this boot capture.
- The latest debug build confirms USB host and MSC tasks start. The user confirmed a flash drive connected to the separate USB OTG Type-C port and performed a post-flash unplug/replug while COM3 was monitored. No root-port attach, enumeration, MSC connect, or mount event appeared; the host is not receiving a USB link. Photo discovery/rendering cannot be tested until the OTG adapter, VBUS/power, drive, or board data path is resolved.
- PHY/source check: in ESP-IDF 6.0.2, an unset `usb_host_config_t.peripheral_map` defaults to controller 0; the ESP32-P4 maps controller 0 to High-Speed UTMI and controller 1 to the internal Full-Speed PHY. The Waveshare BSP leaves `skip_phy_setup` false, so the host library selects UTMI automatically; there is no separate PHY selector in this project's `sdkconfig`. The BSP's `bsp_usb_host_start()` only installs the host library and its event task; its power-mode/current arguments are documented unused, and this function does not enable VBUS through a GPIO or I2C expander. The user reports 0 V/no output on the OTG port while powering from a PC USB port; identify the PCB revision and verify the schematic's VBUS switch circuit before adding GPIO control.
- USB enumeration debug traces are compiled in (`CONFIG_LOG_MAXIMUM_LEVEL_DEBUG=y`) while app default logging stays at INFO. `storage_mgr` raises USB host, MSC, and enumeration tags to DEBUG and logs device VID:PID/capacity and queue/mount errors.
- Slideshow and weather task stacks now allocate from PSRAM with internal-RAM fallback; latest boot shows both tasks start. The photo scanner recursively searches the mounted storage root (depth limit 4, max 512 files) so images under `Photos/`, `DCIM/`, or other folders are discoverable.
- The Waveshare [MIPI-DSI display example](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X/ESP-IDF#7-mipi-dsi-display-example) covers display initialization/color bars and the following LVGL HMI example covers LVGL image rendering. Neither example configures USB host or MSC. The board display pipeline already initializes successfully in this firmware.
- The onboard microSD mount originally returned `ESP_ERR_NOT_FOUND`. ESP-IDF 6.0.2 source tracing showed that ESP-Hosted initializes the P4's shared SDMMC controller before `app_main`; the TF mount must add Slot 0 without allocating a second controller. The application uses the ESP-Hosted shared-host callbacks and the P4 default Slot 0 pin map. On 2026-12-22 the 2,095,008-byte (`0x1ff7a0`) app image was rebuilt and flashed to COM3 with hash verification. The card mounted successfully. A too-long NVS key had blocked the format step; changing it to `tf_fmt_state` allowed the authorized one-time format to complete and `/sdcard/Photos` to be created.
- A separate read-only Waveshare Slot 0 probe without ESP-Hosted had timed out. Its earlier pin diagnostic measured CLK/CMD/D0-D3 release times of 2284/126/126/265/273/258 cycles. The latest full app boot now mounts successfully, so the prior probe result did not reproduce the app's complete initialization path. The card was formatted once after the user-authorized mount, and the photo directory is ready.
- The saved Wi-Fi profile connected successfully. SNTP initially timed out, then the HTTPS request reached certificate verification but failed with “No matching trusted root certificate found”; local weather is therefore not verified.
- The ESP32-C6 co-processor reports host firmware `2.13.0` versus co-processor version `0.0.0`. Wi-Fi did connect, but the vendor-matching C6 firmware remains unavailable; do not flash a generic image.
- The serial monitor was stopped after capturing boot output; COM3 is free.

To repeat the flash:

```powershell
Set-Location 'C:\piframe-build-src'
$eim = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Espressif.EIM-CLI_Microsoft.Winget.Source_8wekyb3d8bbwe\eim.exe"
& $eim run 'idf.py -p COM3 flash' v6.0.2
```

To capture serial logs:

```powershell
& $eim run 'idf.py -p COM3 monitor' v6.0.2
```

Exit the monitor with `Ctrl+]`. The latest boot confirms the TF card mounted and `/sdcard/Photos` was created after the authorized one-time format. No photos were uploaded during this deployment check; the previously noted seven files in `D:\test` and photo rendering remain unverified. Upload selected images through `http://192.168.4.1` to test the full slideshow path.

## Important constraints

- Deployment to the board and TF mounting have succeeded; photo decoding/rendering remains unverified until tested with images.
- Use the confirmed COM3 only while it remains the board's current USB-UART assignment; recheck Windows if the board is reconnected or the port changes.
- Keep the original workspace and its existing user files intact. The temporary clone/build location is `C:\piframe-build-src`.
- The original workspace path has a space and is known to fail with this generated Ninja build; do not retry the same build there without a path-safe solution.


## 2026-12-22 runtime-log findings and corrective actions

The supplied COM3 monitor capture shows:

- Display/touch initialize successfully at 1280x800 and the TF card mounts at `/sdcard`.
- `photo_mgr` indexes two JPEG files under `/sdcard/Photos`. Thus this boot's TF mount and filename scanner are working.
- `JPEG_DEC` / `lv_decoder_v9` cannot parse either file's JPEG header after the decoder's 1 KiB and 8 KiB header probes. The full image decode never starts. Use `tools/prepare_photos.py` to normalize the camera originals to 1280x800 baseline JPEG before copying them back to `Photos`. Do not format the TF card again; it is already mounted and contains the two images.
- ESP-Hosted starts with `Transport: SPI` and SPI pins GPIO 9/8/10/7/6/11/12, then fails to find the C6 slave after repeated resets. Waveshare's current board-specific compatibility note identifies the P4-to-C6 link on this board as SDIO, and specifies ESP-IDF 6.0 host dependencies `esp_wifi_remote >=1.6,<2.0` and `esp_hosted >=2.12,<3.0`. The committed defaults now explicitly enable SDIO availability and select SDIO, and disable SPI selection. The locally generated `sdkconfig` can override defaults; back it up and regenerate it before the next build.
- The Wi-Fi setup HTTP server, hotspot, and weather task do not start after the ESP-Hosted init failure. The geolocation/weather endpoints are not exercised in this capture. Do not troubleshoot weather TLS until Hosted Wi-Fi reports a working link and the station obtains an IP.
- The UI now raises the POWER OFF button above the Wi-Fi setup overlay and other UI panels after overlay ordering changes. This is a source change; confirm on the physical display after the rebuilt image is flashed.

### Clean configuration, build and deploy

Run from `C:\\piframe-build-src` in the EIM ESP-IDF 6.0.2 shell:

```powershell
Copy-Item .\sdkconfig .\sdkconfig.before-sdio.bak -ErrorAction SilentlyContinue
Remove-Item .\sdkconfig -Force -ErrorAction SilentlyContinue
idf.py fullclean
idf.py reconfigure
Select-String -Path .\sdkconfig -Pattern 'ESP_HOSTED_(SDIO|SPI)_HOST_INTERFACE|ESP_HOSTED_PRIV_SDIO_OPTION'
idf.py build
idf.py -p COM3 flash monitor
```

Before flashing, confirm the generated `sdkconfig` has `CONFIG_ESP_HOSTED_SDIO_HOST_INTERFACE=y`, `CONFIG_ESP_HOSTED_PRIV_SDIO_OPTION=y` and SPI is not selected. In the boot log, the ESP-Hosted transport must identify SDIO, not SPI. If it still chooses SPI or reports no C6 link, stop and share the generated config lines and full Hosted startup log. The Waveshare board uses factory C6 hosted firmware; do not flash a random or generic C6 image.


## ESP-IDF 6 cJSON component declaration

Keep `espressif/cjson: "^1.7.19"` in `main/idf_component.yml`. Do **not** add `cjson` or the removed built-in `json` component to `PRIV_REQUIRES` in `main/CMakeLists.txt`. ESP-IDF 6's migration guide specifies the Component Manager manifest as the dependency source; the C source can continue including `cJSON.h`. After pulling this correction, run `idf.py reconfigure` so Component Manager resolves the declared package, then build.
