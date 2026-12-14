# HueLeaf Base Community Firmware

[中文](README.md) · [GitHub Release](https://github.com/tankey33/ESP32-C5-display-epd-3.7inch-480x720/releases/tag/v2026.12.14.3) · [Release notes](RELEASE.md) · [Changelog](CHANGELOG.md) · [Build report](BUILD-REPORT.md)

HueLeaf Base is an offline-capable desk display for the OSPTEK HueLeaf Base ESP32-C5 and its 3.7-inch, 480 × 720 six-color EPD037A02 panel. Configure it from the built-in browser interface on a phone or computer.

## v2026.12.14.3

This release is a **source preview**. The supplied report documents host-side checks. ESP-IDF target compilation and hardware verification remain pending. The archive contains source and build scripts.

- Countdown dashboard with holidays, recurring reminders and custom events.
- SD photo gallery, browser cropping and rotation, color modes and calibration tools.
- Calendar, cached weather, daily quotes, tasks, trips and historical events.

See the [technical update](docs/UPDATE-2026.12.14.3.md), [layout specification](docs/layout-spec.md) and [data sources](docs/data-sources.md).

## Build and install

Install ESP-IDF 5.5.4 for ESP32-C5. Back up the SD card and device settings before upgrading.

- **Windows** · Run `Build-Firmware.bat` from the extracted archive. After a successful build, use `Flash-Firmware.bat`.
- **macOS** · Activate ESP-IDF, enter the `source` directory and run `idf.py build`. To update a compatible installation, use `idf.py -p /dev/cu.YOUR_PORT app-flash`.

Check the target board and build output before flashing. Use the management URL shown on the device. For controls, setup, offline data and recovery, see the [full Chinese guide](README.md).

## Upstream and licenses

Based on [OSPTEK HueLeaf Base](https://gitee.com/osptek/devkit-hueleaf_base). See [LICENSE](LICENSE) and [NOTICE](NOTICE.md) for third-party attribution.
