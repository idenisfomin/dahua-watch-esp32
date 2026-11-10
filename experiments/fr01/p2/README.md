# FR-01/P2: isolated contracts, не рабочий reconnect

- ledger.c/.h:32-byte record codec, host journal load, renewable slow permit
  через30–35min каждого boot; подтверждение записи до permit. Никаких NVS calls.
- drain.c/.h: bounded8-slot owner protocol для admission/revoke/cancel/retirement.
  Никаких socket calls. Model proof/open не является NETWORK_VALIDATED.
- tests/*ORACLE.md записаны до реализации. Исторический P1 oracle не меняется.
- tests/independent_checks.c — отдельный проверяющий агент, bounded enumeration.

Из корня проекта:

```sh
PATH=/usr/bin:/bin:/usr/sbin:/sbin sh experiments/fr01/tests/run.sh
P2_TSAN=1 sh experiments/fr01/p2/tests/run.sh
sh experiments/fr01/p2/tests/run_independent.sh
```

Общий compile-only target experiments/fr01/idf компилирует оба модуля, но его
app_main не открывает gate, не пишет storage и не вызывает reboot. Все API
single-owner; объекты обнуляются ровно один раз. Missing/corrupt storage не
provision автоматически. Ledger replay не выявляется CRC, но не сокращает
полную boot задержку. Endless power cycling может препятствовать liveness.
[Архитектура](../../../docs/FR01_P2_CONTRACTS.md),
[SDK evidence](../../../docs/FR01_P2_SDK_STORAGE_RESTART.md),
[проверки](../../../docs/FR01_P2_VERIFICATION.md).
