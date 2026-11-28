# Roadmap

- v2.1: standard OBD-II Advanced Diagnostics; validate on KG/6168.
- v2.2: documented UDS session management and authorized Security Access, read-only module scan.
- v2.3: DPF service adaptation after confirmation of ECU-specific DID, encoding, conditions and legitimate authorization.
- Later: UDS snapshot/extended data, coding and comfort profiles, persistent report archive.

- Validate current firmware on stationary T6, confirm ignition-controlled supply and unpowered CAN loading.
- Validate experimental DPF and DSG values against a reference diagnostic tool.
- Extend read-only diagnostic mappings and supported ECUs.
- Test Hermes installation and history access on Raspberry Pi.
- Add persistent event history, notifications and trip analysis.
- Improve authentication, OTA rollback/signatures and automated build checks.

No arbitrary ECU writes or automatic vehicle wake-up.
