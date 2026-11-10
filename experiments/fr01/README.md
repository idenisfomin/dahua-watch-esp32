# FR-01: изолированная проверка политики recovery

Не production reconnect. Архитектура и предпосылки зафиксированы до кода:
[Architecture & Proof](../../docs/FR01_RECOVERY_ARCHITECTURE.md),
[oracle](tests/ORACLE.md). Здесь нет SDK network/storage/reboot adapter и нет
перехода NETWORK_VALIDATED. Не использовать CONNECT/REBOOT action как команду
устройству без отдельной интеграции и доказательства предпосылок.

- recovery_policy.c/.h — общий C11 owner-only coordinator. Не более 6 расходуемых
  permits на доверенный ledger; reservation до CONNECT, bounded jitter/backoff,
  persist/DHCP/drain deadlines, sticky SAFE_OFFLINE. Ledger backend НЕ реализован.
- tests/controller_counterexample.c включает настоящий G1.1 controller.c.
  Воспроизводит old GOT после нового connect; snapshot valid не source identity.
- idf — отдельный compile-only ESP32-S3 проект с тем же recovery_policy.c.
  app_main использует недоверенный ledger и остаётся SAFE_OFFLINE. Никаких
  credentials, Wi-Fi, reboot или Flash/NVS API. Не прошивать рабочую плату.

```sh
# Из корня репозитория
sh experiments/fr01/tests/run.sh
T201G_TSAN=1 sh firmware/esp32s3-diagnostic/tests/run.sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/fr01/idf
idf.py -DIDF_TARGET=esp32s3 reconfigure build size
# После сборок всех трёх проектов, из корня:
python3 experiments/fr01/tests/check_isolation.py
```

trusted=true/FR01_PERSIST_OK — явные доверенные входы будущего backend, НЕ
доказательство, которое предоставляет эта библиотека. Нельзя сбрасывать budget
при boot или получать trusted из GOT/ACK. RTC_NOINIT и NVS storage не добавлены.
Ни успешный host-test, ни compilation не доказывают liveness реальной сети.
Повторный init того же policy запрещён. Новый объект в тесте моделирует boot;
на устройстве очистка struct не является разрешённым заменителем реального reset.

## Продолжение P2

Историческая шестислотовая policy не изменена. Новые долгосрочные ledger/drain
contracts находятся в [p2/](p2/README.md) и не активированы в production или
существующей диагностике. Compile target включает их с закрытым допуском.
Основной host runner теперь использует POSIX grep вместо rg; ошибка инструмента
не пропускает проверку утечки. [Результаты P2](../../docs/FR01_P2_VERIFICATION.md).
