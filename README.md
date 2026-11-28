# VW T6 Diagnostic Gateway

Firmware v2.1 Advanced Diagnostics AUTO for LILYGO T-2CAN-FD (ESP32-S3), classic CAN B at 500 kbit/s, plus read-only Hermes vehicle skill v1.2 and Home Assistant MQTT discovery.

- [Advanced diagnostics v2.1](docs/ADVANCED_DIAGNOSTICS.md)
- [Firmware documentation](docs/FIRMWARE.md)
- [Hermes / Home Assistant installation](docs/INTEGRATION.md)
- [Roadmap](ROADMAP.md)
- [Changelog](CHANGELOG.md)

Build locally: `cd firmware && pio run -e t6`. OTA file: `firmware/.pio/build/t6/firmware.bin`. Stop diagnosis and ensure stable power before updating. AUTO requires verified ignition-switched power; never leave this firmware actively polling a parked vehicle on permanent power. Experimental DPF/DSG mappings remain unverified. No ECU write or regeneration functionality.

Hermes uses MQTT subscriptions and optional Home Assistant history GET requests; no vehicle commands. Configure credentials locally from the example file. Keep this repository private; firmware retains the original default setup AP password, and local HTTP/MQTT security limitations apply.

v2.0 compiled in CI; v2.1 requires its own CI result and stationary hardware verification. No UDS coding, ash adaptation or all-module clear.
