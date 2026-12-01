# План дальнейшей разработки / Roadmap

Номера ниже — целевые, не обещание готовности; новая версия получает собственную ветку только после появления исходников. Приоритет — корректная сервисная адаптация DPF после физической очистки, без экспериментальной записи.

| Версия | Модуль | Критерий готовности |
|---|---|---|
| v2.0 | AUTO Diagnostic Gateway | CI прошёл; базовый режим, MQTT, OTA, UDS-профиль |
| v2.1 | Advanced Diagnostics | CI и тест на стоянке; стандартные DTC, стоп-кадр, readiness, защищённый clear |
| v2.2 | Diagnostic Session & Security Access | Документированные сессии и легитимная авторизация; корректная обработка отказов, без подбора ключей |
| v2.3 | DPF Service Manager | Подтверждённый ECU-specific DID, формат и единицы ash, заводская процедура, резервное значение, запись только после подтверждения владельца и повторное чтение |
| v2.4 | Full Vehicle Scan | Проверенные адреса/маршрутизация блоков, безопасное чтение идентификации и DTC |
| v2.5 | Coding Manager | Чтение и резервирование кодировок, проверенные комфортные функции; запрет произвольной записи |
| v2.6 | Adaptation Manager | Проверенные каналы, диапазоны, условия и журналирование |
| v2.7 | Coding Studio + Hermes | Интерфейс Raspberry Pi, сравнение кодировок, анализ и история, Hermes только чтение |
| v3.0 | Diagnostic platform | Надёжность, тестирование, документированная совместимость |

## Параллельные задачи
- Проверить питание по зажиганию, нагрузку CAN при выключенном адаптере и стабильность сети.
- Сверить экспериментальные DPF/DSG значения с диагностическим инструментом; неизвестное не считать нулём.
- Проверить Hermes и HA на Raspberry Pi; долговременный архив диагностических событий, затем уведомления и поездки.
- Расширенные UDS snapshots/extended data после подтверждения ECU.
- Улучшить аутентификацию, подписи OTA, откат, воспроизводимость сборок и тесты.

## Правила перехода
CI не заменяет тест на автомобиле. Сначала чтение на стоянке; операции изменения допускаются только по проверенной сервисной процедуре, с явным подтверждением владельца. DPF ash не сбрасывается при обычной регенерации. Не реализовывать обход авторизации, подбор ключей, произвольную запись или автоматическое пробуждение автомобиля.

## v2.2 scope update
Session test implemented; Security Access authorization remains pending documented ECU-specific procedure. Automatic archive collection and full DTC dictionary remain future work. v2.3 ash adaptation gated on verified procedure.

## v2.3 update
Read-only DPF service preview implemented. Validate session and candidate responses on KG/6168. Ash adaptation remains gated on documented procedure and authorization; no experimental write.

## v2.3.1
Build fix for ambiguous index symbol. After successful build, verify the read-only DPF service report on the stationary vehicle before proceeding with any further service development.

## v2.3.2
Default-session DPF compatibility fix based on actual vehicle responses. Validate reports and candidate scales against reference tool; documented authorization and ash adaptation remain pending.

## v2.3.3
Monitor eight existing candidate readings, archive MQTT samples locally, correct journal. Validate reference values, pressure/temperature and regeneration mapping separately before service adaptation.

## v2.3.4
Read-only identity and original Ash candidate research. Obtain exact OEM diagnostic dataset and approved service procedure before implementing authorization or any write. v2.4 full vehicle scan deferred.

## v2.3.5
Confirmed ECU dataset name; capture baseline and require actual OEM service documentation before implementing any adaptation. Dataset revision 004013 is an external lead only.

## v2.3.6
Record actual cleaning measurements and compare diagnostic snapshots. Actual adaptation remains blocked by missing OEM procedure and exact diagnostic description. Full scan deferred.

## v2.3.7
Evidence manifest for future offline diagnostic description comparison. Offline ODX importer not implemented; acquire licensed data and approved service procedure first. Actual adaptation remains blocked.

## v2.3.8
Check standard PID support before physical decoding; validate sensor layouts and collect full cycle. Auto profile, offline ODX importer and adaptation remain deferred.

## v2.3.9
EGT monitoring and history. Validate full cycle before regeneration inference; auto profile and adaptation remain deferred.

## v2.3.10
Validate optional profile and offline hypotheses on normal driving. Pressure, verified regeneration state, ODX and adaptation remain unresolved.

## v2.3.11
Validate PID73 availability and standard pressure evidence; acquire exact licensed G505 description if unsupported. Ash adaptation remains blocked.

## v2.3.12
Compare sourced candidate raw responses at engine off and idle, then seek exact ECU mapping; no ash adaptation until verified.

## v2.3.13
Compare default/extended evidence and verify return; acquire exact dataset before adaptation.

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
