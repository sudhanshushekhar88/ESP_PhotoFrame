# Validation report — Digital Photo Frame V3

Date: 2026-12-11

## Automated checks

| Check | Result | Notes |
|---|---|---|
| Python syntax | PASS | `python3 -m py_compile tools/prepare_photos.py` |
| Photo preparation | PASS | 2 test images converted to 1280 x 800 baseline JPEG; JSON sidecars generated |
| Audio assets | PASS | Four 22.05 kHz, 16-bit PCM WAV files, 16 seconds each |
| TMP102 numeric conversion | PASS | 25.0 °C, -10.0 °C, -128.0 °C and 127.9375 °C vectors |
| Component manifest YAML | PASS | Parsed successfully with PyYAML |
| Partition layout | PASS | Final data partition ends at 0x2000000 (32 MiB) |
| ZIP archive | PASS | `unzip -t` reports no errors |
| ESP-IDF compilation | BLOCKED | ESP-IDF is not installed; `idf.py` is unavailable |
| Hardware bench test | NOT RUN | Physical Waveshare board and external modules not connected |

## Fix made during re-check

TMP102 output is a signed 12-bit two's-complement sample in bits 15:4. The initial firmware shifted a signed 16-bit value and then applied a sign test to the wrong bit position. The implementation now masks to 12 bits and explicitly sign-extends before converting to Celsius.

## Pin mapping note

The GPIO-to-header assignment used by `main/dpf_config.h` is:

- GPIO48 → physical header pin 1 (fan MOSFET gate)
- GPIO47 → physical header pin 3 (IR receiver OUT)
- GPIO52 → physical header pin 4 (TMP102 SCL)
- GPIO46 → physical header pin 5 (TMP102 SDA)

Use the Waveshare schematic and board revision silkscreen as the electrical authority. The pin numbers here are the board's expansion-header numbering, not Raspberry Pi HAT signal conventions.

## Release status

This is a **source release / first bring-up candidate**, not a compiled or hardware-validated binary release. Do not attach the 2S2P battery pack directly to the board battery header based only on connector shape; the custom UPS/power path is not controlled by this application firmware.
