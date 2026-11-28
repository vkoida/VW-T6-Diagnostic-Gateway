# v2.1 Advanced Diagnostics (engine OBD-II)

## Use
1. Verify ignition-switched power and stable supply; park, engage parking brake, engine off and ignition on. Wait for active OBD polling and PID discovery.
2. Open http://192.168.0.155/diagnostics (or current adapter IP). Authenticate as admin with existing OTA password.
3. Select Read DTC / Freeze Frame / Readiness. Normal polling pauses temporarily and sensors are marked unavailable; no experimental UDS during the read. The job proceeds in bounded steps. It aborts on stop, lost network/CAN, movement checks, or timeout.
4. Save JSON; CSV includes one record per section with its JSON payload. Report is in RAM until next report/reboot. Copy to Pi for durable history.
5. Repair the actual fault. To clear emissions-related ENGINE codes only, obtain a new report and export its JSON. The report must have valid stored DTC, readiness and a confirmed frame trigger; if a frame exists, advertised selected freeze PIDs must read successfully. Missing optional pending/permanent replies are reported explicitly and not interpreted as zero.
6. Confirm the saved file, stationary vehicle, engine off and repair; type CLEAR ENGINE DTC. Within two minutes of report completion, the adapter rechecks the stored codes and obtains fresh physical RPM=0, speed=0 and voltage 11.8–15.5 V (conservative project guard, not VW specification). Missing or conflicting responses prevent a write. One physical Mode 04 request to 7E0, no retry. Positive 44 is acceptance, not proof all faults disappeared. Negative/unknown results are shown explicitly; verification reads stored/pending/permanent codes, readiness and frame trigger. Download updated report.

## Scope and limits
- 03/07/0A CAN count-byte DTCs; 02 frame number 0 with triggering DTC and supported selected PIDs (13 measurements), 01 PID 01 readiness (diesel/spark monitors). No response differs from zero codes and no frame.
- The report does not include every proprietary or standard freeze-frame PID. Unsupported or missing data are explicit. No UDS 19 04/06, full vehicle scan, Security Access, DPF ash reset, coding, ECU writes other than the explicit engine service 04, or routine control.
- Service 04 may reset emissions readiness and remove diagnostic evidence; permanent codes may remain. Do not clear to conceal faults or avoid inspection. Repair first and re-run the required drive cycles. To build read-only, set ENABLE_ENGINE_DTC_CLEAR false in config.h.
- Physical ECU responses are checked, but firmware cannot independently verify parking brake or ignition wiring. HTTP Basic authentication and MQTT are local plaintext; do not expose to WAN. No claim of atomic/durable browser download: operator must confirm actual saved file. No automatic clear, no MQTT clear command and no Hermes clear.
- Non-retained MQTT events: vehicle/t6/diagnostics/dtc/stored, /dtc/pending, /dtc/permanent, /freeze_frame, /readiness, /clear_result, /report_state. Each includes report_id, phase, section, uptime_ms, data. QoS 0 may lose events; browser JSON is authoritative. Uptime is not UTC.
- JSON and CSV export available from /diagnostics; no permanent report storage on ESP32. Hermes v1.2 supports capture and optional file export, not scheduled archiving.
- No vehicle validation of v2.1 yet. Test read only while parked before using clear. Confirm previous version backup and CI success before flashing.

Protocol references: https://icanhack.nl/knowledge-base/diagnostics/obd-ii/ and https://obd2pid.com/pids/01-01 .
