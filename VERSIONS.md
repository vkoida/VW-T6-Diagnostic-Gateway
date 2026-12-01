# Каталог версий / Version catalog

Каждая версия прошивки хранится в отдельной ветке с полным набором исходников, PlatformIO-конфигурацией, совместимыми скриптами Hermes, документацией и CI. Ссылки на SHA фиксируют точный исходный код, даже если документация в ветке впоследствии дополнена.

| Версия | Ветка | Исходный коммит | Hermes | Сборка | Проверка на автомобиле |
|---|---|---|---|---|---|
| v2.0 AUTO | [v2.0-auto](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.0-auto) | [3d0b7ca](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/commit/3d0b7cadfbe3c471fe0dbe4e376bc9d62bbeac0a) | v1.1 | [CI success](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/actions/runs/46081319136) | Базовая телеметрия подтверждалась на более ранних версиях; полный тест именно этого коммита не задокументирован |
| v2.1 Advanced Diagnostics | [v2.1-advanced-diagnostics](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.1-advanced-diagnostics) | [1eb8809](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/commit/1eb88096f06413893c76156743ebb1dc5833aa11) | v1.2 | [CI run](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/actions/runs/46142818925), проверяйте итог | Не подтверждена |

## Описания
- [v2.0 AUTO](docs/versions/v2.0.md)
- [v2.1 Advanced Diagnostics](docs/versions/v2.1.md)
- [План развития](ROADMAP.md)
- [Правила выпуска и компиляции](docs/VERSIONING.md)

Версии 1.x из прежних архивов пока не импортированы в этот GitHub-репозиторий. Не считать их доступными ветками.

## v2.2
[v2.2-session-manager](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.2-session-manager) — [description](docs/versions/v2.2.md). CI and hardware verification pending.

## v2.3
[v2.3-dpf-service-manager](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3-dpf-service-manager) — [description](docs/versions/v2.3.md). CI and hardware pending.

## v2.3.1
[v2.3.1-build-fix](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.1-build-fix) — [description](docs/versions/v2.3.1.md). Fixes reported v2.3 compilation failure; CI and hardware verification pending.

## v2.3.2
[v2.3.2-dpf-compatibility](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.2-dpf-compatibility) — [description](docs/versions/v2.3.2.md). CI and hardware pending.

## v2.3.3
[v2.3.3-dpf-monitoring](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.3-dpf-monitoring) — [description](docs/versions/v2.3.3.md). CI and vehicle test pending.

## v2.3.4
[v2.3.4-adaptation-research](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.4-adaptation-research) — [description](docs/versions/v2.3.4.md). Build and vehicle test pending.

## v2.3.5
[v2.3.5-adaptation-baseline](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.5-adaptation-baseline) — [notes](docs/versions/v2.3.5.md). CI and vehicle validation pending.

## v2.3.6
[v2.3.6-dpf-service-preparation](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.6-dpf-service-preparation) — [notes](docs/versions/v2.3.6.md). Build and vehicle validation pending.

## v2.3.7
[v2.3.7-diagnostic-evidence](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.7-diagnostic-evidence) — [notes](docs/versions/v2.3.7.md). Build and vehicle validation pending.

## v2.3.8
[v2.3.8-standard-dpf-evidence](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.8-standard-dpf-evidence) — [notes](docs/versions/v2.3.8.md). CI and vehicle validation pending.

## v2.3.9
[v2.3.9-dpf-live-analytics](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.9-dpf-live-analytics) — [notes](docs/versions/v2.3.9.md). Validation pending.

## v2.3.10
[v2.3.10-regeneration-monitoring](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.10-regeneration-monitoring) — [notes](docs/versions/v2.3.10.md). Validation pending.

## v2.3.11
[v2.3.11-dpf-pressure-research](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.11-dpf-pressure-research) — [notes](docs/versions/v2.3.11.md). Validation pending.

## v2.3.12
[v2.3.12-extended-uds-research](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.12-extended-uds-research) — [notes](docs/versions/v2.3.12.md). Validation pending.

## v2.3.13
[v2.3.13-diagnostic-session-research](https://github.com/vkoida/VW-T6-Diagnostic-Gateway/tree/v2.3.13-diagnostic-session-research) — [notes](docs/versions/v2.3.13.md). Validation pending.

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
