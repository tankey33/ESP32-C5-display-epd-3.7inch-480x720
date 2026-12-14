# HueLeaf Base Community Firmware

**Current release: v2026.12.14.4 (source candidate).** Redesigned countdown rows, automatic anniversary/age labels, validated annual holiday schedules, offline estimates explicitly marked, and configurable HTTPS sources. Existing photo modes and OTP retained. See [release notes](docs/UPDATE-2026.12.14.4.md) and [build report](BUILD-REPORT.md). The candidate build report records host checks. No prebuilt binaries are included. The official WeChat mini-program demo is a separate precompiled firmware; compatibility is not implemented in this community build. See [official mini-program compatibility](docs/official-miniprogram.md).


[简体中文](README.md) · [GitHub release notes](RELEASE.md) · [Third-party notices](NOTICE.md)

An ESP-IDF firmware fork for OSPTEK's HueLeaf Base, an ESP32-C5 board with 4 MB flash, a PCF8563 RTC, a microSD slot, and a 3.7-inch 480 × 720 six-color EPD037A02 panel. It builds on the manufacturer's `examples/3.7einkDvb` project at commit `a34b55b168e0e6e12fc6215c6706e7a850e2d6a4`. [Original project](https://gitee.com/osptek/devkit-hueleaf_base) · [Panel documentation](https://gitee.com/osptek/display-epd-3.7inch-480x720/tree/main/versions/EPD037A02)

## v2026.11.30.13 · Native glyphs, photos and quotes (source candidate)

Built on the verified v2026.11.30.2 display-only descendant of v2026.11.26.2. Wi-Fi, sync, main task, partition table and sdkconfig remain unchanged from that base. No ESP-IDF build or hardware acceptance has been run here. Run Build-Firmware.bat before flashing; do not erase NVS or SD data.

- Native 20–128 px embedded glyphs; legacy bitmap scaling removed from dashboard text and to-do labels. Unsupported characters fall back to a box. The offline full-font generator is included, but SD FONT.BIN runtime loading and upload are not implemented.
- Linear-light Lanczos, OKLab output sharpening, calibrated tetrahedral lookup, blue-noise and edge-aware diffusion for the new photo presets. The classic quantizer is unchanged for the tested fixture; the packed frame format is unchanged.
- Persistent sequential/random quote rounds and same-day snapshot; up to 128 unique entries. The existing TSV HTTP response is preserved, with a separate settings endpoint.
- Standard OTP is default. Experimental clear mode repeats the uploaded frame; time-saving mode still uses one full OTP refresh. Custom LUT and sensor temperature compensation are not enabled without verified panel documentation.

See [test report and limitations](docs/UPDATE-2026.11.30.13.md) and [waveform notes](docs/waveform-notes.md).

## v2026.11.25.1 · Sync and photo processing

- Status and Network shows sync results, retries, disk space and up to 50 in-memory log entries. Sync Now and the configurable daily window are available here.
- With saved router credentials, startup, day rollover and the daily window can trigger a short Wi-Fi session. The default window is 03:30–05:30 China Standard Time. Automatic connections are skipped below 10% battery. Sync and web requests defer Wi-Fi shutdown.
- Forecasts are marked successful after complete data is saved. History coverage is checked by date. New trip and history cache records add metadata and integrity fields while remaining compatible with existing files.
- Photo processing includes four dither algorithms, adjustable ink colors, image presets, Worker rendering and original-crop comparison. Album reorder settings stay in the browser. The OTP waveform still uses full-panel refresh. Default color values are estimates until calibrated on hardware.


## Features

- Send text and process photos in the device web console. Crop or rotate a picture, show it immediately, or save originals and display frames separately on SD. The gallery supports batch uploads, thumbnail selection and removal.
- Use a monthly calendar, a seven-day weather clock (Yangzhou by default), a lunar date and literary quote page with daily almanac entries, or a to-do list with deadlines and adjustable type.
- Save up to 12 manually entered train or flight itineraries. Choose a destination from the offline China place index, preview arrival-day weather when available, pin a trip or follow the automatic selection. Trips are pruned seven days after arrival. The forecast is cached on SD for arrivals from today through seven days ahead. On the arrival date, opening the itinerary triggers a fresh forecast if online fetching is enabled and the device is connected. The weather section shows the arrival date.
- Read On This Day events from a seven-day SD cache. Annual almanac files for 2026 and 2027 are bundled and can be written to the SD card.
- Pick pages for timed rotation and set the interval in minutes. Set black-and-white or color per page. Both use a full-panel refresh, usually around 30 seconds. The clock updates when the page redraws.

The router IP QR code returns to the previous page or carousel after 60 seconds; Manually enabled Wi-Fi stays on until explicitly turned off. The history page uses the APIHz mainland China endpoint and accepts a personal developer ID and key if the public demo is rate limited. Existing cached entries remain readable.

## Prepare and flash

Use a data-capable USB-C cable, a backed-up FAT32 microSD card, Python 3 and the matching board and screen. Open PowerShell or Terminal in the extracted release directory. The steps below pin esptool 4.13.0.

**Windows PowerShell**

```powershell
[System.IO.Ports.SerialPort]::GetPortNames()
py -3 -m venv .venv
$py = ".\.venv\Scripts\python.exe"
& $py -m pip install "esptool==4.13.0"
$port = "COM4"  # Replace with your port
& $py -m esptool --chip esp32c5 --port $port flash_id
Get-FileHash .\firmware\*.bin -Algorithm SHA256
& $py -m esptool --chip esp32c5 --port $port --baud 460800 write_flash 0x10000 .\firmware\hueleaf-app-0x10000.bin
```

**macOS Terminal**

```bash
ls /dev/cu.*
python3 -m venv .venv
. .venv/bin/activate
python -m pip install "esptool==4.13.0"
PORT=/dev/cu.usbmodemXXXX  # Replace with your port
python -m esptool --chip esp32c5 --port "$PORT" flash_id
(cd firmware && shasum -a 256 -c SHA256SUMS.txt)
python -m esptool --chip esp32c5 --port "$PORT" --baud 460800 write_flash 0x10000 firmware/hueleaf-app-0x10000.bin
```

These commands update the application on a board using the factory partition layout. To check the existing layout, run `read_flash 0x8000 0xC00 current-partitions.bin` with the same esptool prefix and compare the file's SHA-256 with the bundled partition table. For a blank board or full installation, use this argument sequence after the esptool prefix. Forward-slash paths work in both shells.

```text
write_flash --flash_mode dio --flash_freq 80m --flash_size 4MB 0x2000 firmware/bootloader-0x2000.bin 0x8000 firmware/partition-table-0x8000.bin 0x10000 firmware/hueleaf-app-0x10000.bin
```

To back up the whole 4 MB chip first, use `read_flash 0x0 0x400000 hueleaf-local-backup.bin` and keep the file private. If esptool stalls at Connecting, hold BOOT, tap RESET, and release BOOT once esptool identifies the chip. Reduce the speed to 115200 if needed.

## Use the device

Hold BOOT to enable temporary Wi-Fi, join the hotspot shown on screen and open `http://192.168.4.1`. Use the Network tab to connect the board to your router when you want new forecasts or historical events. The hotspot runs at 5 GHz and the console is intended for a trusted local network. Manually enabled management Wi-Fi stays on until turned off with BOOT or the web switch.

| Button | Action |
| --- | --- |
| BOOT single press | Next enabled page |
| BOOT double press | Rotate 90 degrees |
| BOOT long press | Toggle temporary Wi-Fi |
| Power single press | Open the chosen shortcut page, then return on the next press |
| Power double press | Show white or restore the last page |

The [Chinese README](README.md) lists the exact SD paths and the full first-install, connection, gallery, trip and troubleshooting workflows.

## Build and contribute

Activate [ESP-IDF v5.5.4](https://github.com/espressif/esp-idf/tree/v5.5.4), then run `idf.py build` from `source/`. Use `idf.py -p YOUR_PORT app-flash` for an application update. A redistributable Noto Sans CJK SC bitmap font is included in this build.

Open an issue or PR to share a solution for unfinished upstream features, documented display tests, or a firmware fork of your own. Include the board, panel, toolchain version, reproduction steps and hardware test results. The code inherits the upstream [Apache-2.0 license](LICENSE). See the [notices](NOTICE.md) for display hardware and third-party licensing.


### v2026.11.25.1 photo processing

Legacy remains the default after synthetic benchmarks. Fine, Sharp and Vivid are available as experimental profiles. Use the advanced display calibration controls to show ink patches, sample a white card and save the palette. Calibrate under even lighting at the operating temperature.


### v2026.11.26.1

Configure a daily Wi-Fi start time in Status and Network. Scheduled Wi-Fi starts syncing immediately and closes around 15 minutes later. Manual Wi-Fi can optionally use the same timeout. The Wi-Fi icon has no rectangular background.


### v2026.11.26.2

The optional Clean Six-Ink preset suppresses isolated chromatic dots in flat areas using the current palette. Legacy remains the default. Existing settings, SD files and the frame protocol remain compatible. [FrameFilm / ForFilm](docs/framefilm-analysis.md)


Inspired by ForFilm’s six-ink workflow, separate preview and editor, and visible job progress. No upstream code, UI assets, or palette values were imported. FrameFilm is GPL-3.0. [FrameFilm / ForFilm](https://github.com/kirmisaki/FrameFilm/tree/main/tools/ForFilm)


### v2026.11.30.1

Native-size Latin glyphs, consistent temperature units, and persistent sequential or shuffled quote selection. The existing quote library format and OTP waveform remain compatible. See docs/waveform-notes.md.

### v2026.11.30.2

- The six-color screen aligns titles, dates, and numerical readings using actual glyph ink bounds.
- The seven-day forecast uses separate high and low rows. Trip forecasts continue to use the arrival date. Wi-Fi setup QR codes resize on rotation.
- Existing configuration, SD data, and the display frame protocol require no migration. See the [layout specification and previews](docs/layout-spec.md).

## v2026.12.01.1 Information layout candidate

Unified weather metrics and forecast, conditional low-battery and stale-data slots, compact required attribution, and display settings. Existing data-plane code, flash partitions, SD formats and frame format are unchanged. New settings use an independent `screen_info_v1` NVS blob. Required attribution is always visible; optional expanded attribution defaults off. Source-only candidate: host checks passed; ESP-IDF build, Web UI runtime and device regression remain required. See `docs/screen-content-audit.md`, `docs/data-sources.md`, and `docs/layout-spec.md`.


## v2026.12.02.1 color calibration
Native six-ink charts, mixture ramps and pair matrix, camera sampling and JSON trace. Improved color-preserving photo defaults. Existing OTP and network settings preserved. See [release notes](docs/UPDATE-2026.12.02.1.md). Source candidate; hardware verification pending.

## v2026.12.02.2 (candidate)
Camera-estimated palette, 12 pair response curves, seven photo modes. Existing OTP remains unchanged; see [release report](docs/UPDATE-2026.12.02.2.md).

## v2026.12.02.3 (candidate)
Optional full initialization before OTP refresh, same-frame A/B diagnostics, phase tracing and camera-based relative color comparison. No custom RAM LUT and no photo quantizer changes. See [report](docs/UPDATE-2026.12.02.3.md).

## v2026.12.02.4 (candidate)
Three daily photo modes, restricted three-ink recipes, near-white/black protection, exact-frame preview and upload trace. Permanent battery buffer fix. OTP/network/partitions unchanged. Source only; build and hardware validation required. [Report](docs/UPDATE-2026.12.02.4.md).

## v2026.12.03.1 multicolor research candidate

The device still uses six-color OTP. No validated EPD037A02/TICKEY multicolor waveform is available. Adds an offline indexed-photo/phase validation tool and capability status, not a physical multicolor driver. See [research notes](docs/UPDATE-2026.12.03.1.md). Source only, no prebuilt BIN.
