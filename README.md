# VW T6 Diagnostic Gateway

Firmware v2.3.2 DPF Service Manager AUTO for LILYGO T-2CAN-FD (ESP32-S3), classic CAN B at 500 kbit/s, plus read-only Hermes vehicle skill v1.2 + local archive utility and Home Assistant MQTT discovery.

- [v2.3.2 compatibility fix](docs/versions/v2.3.2.md)
- [v2.3.1 hotfix](docs/versions/v2.3.1.md)
- [v2.3 release notes](docs/versions/v2.3.md)
- [v2.2 release notes](docs/versions/v2.2.md)
- [Advanced diagnostics v2.1](docs/ADVANCED_DIAGNOSTICS.md)
- [Firmware documentation](docs/FIRMWARE.md)
- [Hermes / Home Assistant installation](docs/INTEGRATION.md)
- [Version catalog / Каталог версий](VERSIONS.md)
- [Versioning and build rules](docs/VERSIONING.md)
- [Roadmap](ROADMAP.md)
- [Changelog](CHANGELOG.md)

Build locally: `cd firmware && pio run -e t6`. OTA file: `firmware/.pio/build/t6/firmware.bin`. Stop diagnosis and ensure stable power before updating. AUTO requires verified ignition-switched power; never leave this firmware actively polling a parked vehicle on permanent power. Experimental DPF/DSG mappings remain unverified. No arbitrary ECU writes or regeneration; explicit guarded engine DTC clear is supported.

Hermes uses MQTT subscriptions and optional Home Assistant history GET requests; no vehicle commands. Configure credentials locally from the example file. Keep this repository private; firmware retains the original default setup AP password, and local HTTP/MQTT security limitations apply.

v2.0 compiled in CI; v2.1 requires its own CI result and stationary hardware verification. No UDS coding, ash adaptation or all-module clear.

## v2.3.3 DPF Monitoring Center
See [v2.3.3 notes](docs/versions/v2.3.3.md). Read-only cache dashboard `/dpf-monitor`, local MQTT history collector, corrected journal. No new ECU write operations.

## v2.3.4 Adaptation Research
Authenticated read-only identity and Ash candidate export at `/adaptation-research`. See [release notes](docs/versions/v2.3.4.md). No authorization or write capability.

## v2.3.5
[Verified identity and DPF baseline](docs/versions/v2.3.5.md); read-only preparation for documented service.

## v2.3.6
[DPF Service Preparation](docs/versions/v2.3.6.md): browser-local maintenance worksheet at `/dpf-worksheet`, diagnostic snapshot comparison, export. No new ECU write capability.

## HA + Hermes integration v1.3
[Deployment and validation](docs/HA-HERMES-INTEGRATION.md). Firmware v2.3.6 unchanged.

## v2.3.7
[Diagnostic evidence export](docs/versions/v2.3.7.md), includes HA/Hermes v1.3 integration. No adaptation writes.

## v2.3.8
[Standard OBD DPF evidence](docs/versions/v2.3.8.md), authenticated `/api/dpf-standard`, raw only, existing profile manual.

## v2.3.9
[DPF Live Analytics](docs/versions/v2.3.9.md): four EGT channels, HA and Hermes history.

## v2.3.10
[Experimental regeneration monitoring](docs/versions/v2.3.10.md): offline evidence analysis, optional volatile profile arm.

## v2.3.11
[DPF Pressure Research](docs/versions/v2.3.11.md): advertised-only PID73 and standard delta decoding, cached evidence and history.

## v2.3.12
[Extended UDS Sensor Research](docs/versions/v2.3.12.md): eight sourced fixed read candidates, cached report.

## v2.3.13
[Diagnostic Session Research](docs/versions/v2.3.13.md), default/extended comparison of eight fixed read candidates.

## v2.3.14
[Diagnostic Database Explorer](docs/versions/v2.3.14.md) — offline lexical ODX/PDX search, evidence catalog, session report comparison and download/copy. Full ODX resolution and adaptation deferred.

## v2.4
[Full Vehicle Scan](docs/versions/v2.4.md) — 16 fixed candidate UDS links, identity/DTC read-only, cached JSON and summary. Gateway installation list and KWP/TP2 support deferred.

## Workshop KB v1.0 (integration branch)
Local PDF full-text search and page retrieval for Hermes. Firmware v2.4 unchanged. [Installation](docs/WORKSHOP-KB.md).

## v2.4.1
[Transport & DTC Reliability](docs/versions/v2.4.1.md) — pending wait, response filtering, physical stationary checks, ASAM read, DTC mask and offline analysis. Workshop KB retained.

## v2.4.2
[Gateway research and ECU inventory](docs/versions/v2.4.2.md) — expanded candidate links, observed ECU catalog and local scan archive. Gateway installation list remains unresolved.

## v2.4.3
[Multi-ECU Diagnostics](docs/versions/v2.4.3.md) — individual scan, hardware/supplier candidates, ten-module catalog, cached report collector. Coding and DTC snapshots deferred.

## v2.4.4
[Vehicle Health integration](docs/versions/v2.4.4.md) — firmware remains v2.4.3; archive-based health, MQTT discovery, HA example dashboard and read-only Hermes. Prior branches preserved.

## v2.4.5
[Adaptive AUTO DPF](docs/versions/v2.4.5.md) — default-on persistent local control, slower normal and unchanged requested heated intervals, no new diagnostic writes.

## v2.4.6
[DPF Data Correction](docs/versions/v2.4.6.md) — signed 208C candidate, negative chart range, backward-compatible history normalization. Branch `v2.4.6-dpf-data-correction`.

## v2.4.7
[Persistent DPF History](docs/versions/v2.4.7.md) — Pi integration release, firmware remains v2.4.6; branch `v2.4.7-persistent-dpf-history`.

## v2.4.8
[Vehicle Trip Recorder](docs/versions/v2.4.8.md) — separate host telemetry SQLite, trip summaries and comparisons. Branch `v2.4.8-vehicle-trip-recorder`. Firmware remains v2.4.6.
