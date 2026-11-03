# Independent oracle P6 HIL metrics

Датировано до HIL-кода; runtime-поведение не гарантировано только на основании mock или build.

- Owner wakeups: 0 -> 1 -> 2 -> 3 после наблюдений.
- max_gap_ms: 0, затем 100, затем 250, затем 251;
  max не уменьшается при меньшем следующем gap.
- HWM FreeRTOS ESP-IDF в **байтах**: первый sample=3000;
  второй=3200 оставляет 3000; третий=2500 оставляет 2500.
- P6 fault observation не стирается при последующих wakeups.
- No resource tickets / active Wi-Fi/TLS / direct Dahua operations.
- Периодический fail-stop: P6 observation <=250ms разрешён
  моделью; >250ms отвергается sticky, независимо от telemetry.
- Mock host scheduler — не является реальной задачей.
- Не читать owner mutable fields из другого FreeRTOS task;
  только atomic metrics.
- HIL compilation + successful boot — не доказывает
  реальное восстановление Wi-Fi без перезагрузки.
