# Changelog

## v2.3.6
- Local service worksheet for measured cleaning results and proposed Ash value, JSON export and before/after comparison.
- Preserve v2.3.5 diagnostic baseline and identity checks. No new authorization or write.

## v2.3.5
- Decode padded ECU identifiers, verify ASAM/hardware/supplier software and collect eight DPF baseline candidates.
- Specific research preflight errors and identity decoder unit tests.
- No new authorization or adaptation write support.

## v2.3.4
- Separate read-only adaptation research report and UI, fixed standardized ECU identification reads, fresh original Ash candidate snapshot.
- Security Access and adaptation writes remain unimplemented; no guessed DID or key.
- Hermes archive accepts research exports and history accepts v2.3.4.

## v2.3.3
- Copy transient ArduinoJson journal strings; clear correct independent report; protect truncated journal rows.
- DPF cache dashboard, profile metadata and MQTT local history collector with tests.
- No new pressure/temperature/regeneration mappings or service writes.

## v2.3.2
- DPF reads in default session, eight response-confirmed DIDs including odometer.
- Separate session and DPF reports, RPM/speed response journal, NRC labels and ECU P2/P2* metadata.
- Default legacy profile enables first eight DIDs only; saved NVS settings preserved.
- DPF report archive and comparison support.

## v2.3.1
- Fix ESP32 newlib strings.h index() collision by renaming the DPF probe cursor to dpfProbeIndex.
- Update firmware version labels; no functional changes to diagnostic requests.

## v2.3 read-only preview
- DPF service page, identity check, fixed candidate reads, raw JSON journal.
- Bounded session and Tester Present; no Security Access or ash writes.

## v2.2
- Readable diagnostic tables, P0674 description and NRC labels.
- Local JSON archive with UTC import timestamp and comparison.
- Bounded engine UDS diagnostic-session test; no key exchange, adaptation or coding.

## Firmware v2.1 / Hermes skill v1.2
- Engine OBD-II stored, pending and permanent DTC, freeze frame 0, diesel/spark readiness.
- Authenticated web report, JSON/CSV export, MQTT events grouped by report ID.
- One-shot, guarded engine DTC clear after repair with pre-clear report and read-only verification.
- Read-only Hermes event capture; no remote clear or automatic storage daemon.
- Codec tests in CI. UDS snapshots, Security Access, DPF ash adaptation deferred.

## Firmware v2.0 AUTO
- Ignition-switched operation; 8-second startup delay.
- Configurable, fixed experimental UDS profile with NVS persistence.
- MQTT keepalive 10 seconds, availability reset and ECU retry handling.
- Existing OTA and local control retained.

## Integration v1.1
- Read-only MQTT status, telemetry, DTC, experimental profile and report.
- Optional Home Assistant entity discovery and history access.
- Recorder configuration fragment.

## v2.3.7
- Authenticated cached diagnostic evidence view and JSON export, retaining experimental mapping labels and raw observations.
- Include HA/Hermes v1.3 integration, collector accepts 2.3.7.
- No new authorization or write capabilities.

## v2.3.8
- Advertised-only standard Mode 01 PID 78–7C raw evidence; bounded polling and cached JSON.
- Existing DPF history collector accepts 2.3.8. No automatic profile or adaptation writes.

## v2.3.9
- Decode standard PID78, four EGT channels, web graph, MQTT discovery and SQLite history.
- C++ and Python test vectors from observed vehicle response.

## v2.3.10
- Local opt-in profile arm within active session, disarm on existing stops.
- Offline possible regeneration completion analysis and tests; collector compatibility.

## v2.3.11
- Add advertised-only PID73 and pressure decoder, correct PID7B length.
- Cached pressure evidence and asynchronous operating context; collector support and tests.

## v2.3.12
- Eight sourced read-only candidate DIDs, guarded one-shot research and RAW/NRC export.
- Collector compatibility; no new physical mappings or writes.

## v2.3.13
- Guarded default/extended session comparison, Tester Present, raw report and return verification.
- Catalog evidence 10F1 positive; physical mapping unverified. Collector compatibility.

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
