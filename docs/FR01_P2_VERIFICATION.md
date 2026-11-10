# FR-01/P2 — проверки, security review и остаток работ

2026-11-02. База `6489edf468f3b435eca2fb138509cf3019c2a3d5`,
рабочая ветка `lab/fr01-p2-recovery-contracts`. Офлайн-проверки библиотечных
контрактов PASS; FR-01 **PARTIAL**, реальное восстановление **BLOCKED / NOT RUN**.
Архитектура: [contracts](FR01_P2_CONTRACTS.md),
[SDK source research](FR01_P2_SDK_STORAGE_RESTART.md).

## Среда и воспроизводимость

Команды ниже выполнялись из `/Users/getapp/Projects/dahua-watch-esp32`, если не
указан иной cwd. macOS x86_64, Apple clang 15, ESP-IDF v5.5.6,
SHA `880a203ae603d08a94d06aa01e0d6761958e5e9e`, Xtensa GCC 14.2.
SDK Git status чист. Никакие SDK source/config не менялись.
Локальные журналы `/tmp/fr01p2-*.log` — evidence этого запуска; они не являются
долговременным хранилищем. Runner/oracle и результаты ниже сохранены в Git.

### Новые и прежние host checks

```sh
PATH=/usr/bin:/bin:/usr/sbin:/sbin sh experiments/fr01/tests/run.sh
P2_TSAN=1 sh experiments/fr01/p2/tests/run.sh
sh experiments/fr01/p2/tests/run_independent.sh
T201G_TSAN=1 sh firmware/esp32s3-diagnostic/tests/run.sh
```

Все четыре runner exit 0. В первом окружении `rg` отсутствовал: теперь используется
POSIX grep, статус его ошибки не трактуется как отсутствие утечки. Сканируются
stdout и stderr. Исторические test/oracle P1 и controller не ослаблены.
Журналы: `fr01p2-no-rg.log`, `fr01p2-tests.log`,
`fr01p2-independent.log`, `fr01p2-diagnostic-host.log` в `/tmp`.

| Проверка | Результат | Объём / границы |
|---|---|---|
| P1 policy и настоящий G1.1 controller | PASS | 9 групп; 20 000 simulated policy boots; сохранён ACK/old GOT counterexample |
| P2 ledger ASan/UBSan | PASS | 33 prefix cuts, 32 byte mutations, 10 000 simulated boots; без настоящей Flash |
| P2 drain ASan/UBSan | PASS | 10 000 повторений **трёх** порядков; 2 pthread по 10 000 итераций |
| P2 drain ThreadSanitizer | PASS | Отдельный запуск host pthread wrapper; не FreeRTOS/SDK race proof |
| P2 Clang Analyzer | PASS | ledger.c, drain.c; diagnostics отсутствуют |
| Отдельный review harness | PASS | 597 870 переходов prefixes девяти действий глубины 6 после init; ASan/UBSan, analyzer test source |
| Прежний diagnostic | PASS | 49 controller scenarios в двух конфигурациях, observer 120 000 событий, mutex gate 10 000; ASan/UBSan/TSan/Clang |

### Матрица отрицательных и crash сценариев

| Сценарий | Oracle / наблюдение | Итог |
|---|---|---|
| Crash до/в середине reserve | Старый или новый valid record; до новой паузы+ACK нет permit | PASS model |
| Crash после persist до ACK | Новый record может сохраниться, permit ещё отсутствует; новый boot полностью ждёт | PASS model |
| SDK-like error после записи | Даже при сохранённом новом record error запрещает permit | PASS model |
| Повреждение ledger | Размер/schema/CRC/reserved/range; обе invalid → fault, одна valid → полный cooldown | PASS model |
| Replay старой valid копии | Принимается, но не сокращает boot cooldown; anti-rollback отсутствует | PASS expected limitation |
| Внезапная потеря питания | Проверены torn-prefix outcomes, не электрические свойства Flash | PASS model / HIL NOT RUN |
| AP отсутствует после шестой неудачи | failures насыщается 6, новые slow permits продолжаются; 10 000 boots | PASS policy |
| AP вернулась | Policy не имеет AP input и не запрещает следующий slow slot; соединение не моделируется | Network recovery BLOCKED |
| Исчерпан бюджет | Временный cooldown возобновляется; sequence UINT64_MAX — maintenance fault | PASS |
| ACK отсутствует/поздний/с неверным readback | Sticky FAULT, никакого permit | PASS |
| Часы назад/таймер overflow/re-init | Fault, нет обхода задержки | PASS |
| Revoke одновременно с admission | Сериализованные порядки: либо операция учтена, либо admission отказан | PASS model |
| Старый completion, тот же slot/новый epoch | Новый ticket не завершается, duplicate игнорируется | PASS |
| Потерянный completion/cleanup error | BLOCKED при deadline/error; поздний success не открывает gate | PASS model |
| Ошибка dispatch cancellation / потеря queue command | d_error блокирует; реальная queue/delivery не реализованы | PASS error input / adapter BLOCKED |
| Зависший TCP/TLS/RPC или SDK shutdown handler | Owner deadline не прерывает внешний вызов | BLOCKED |
| Старое GOT после ACK/CONNECT2 | Настоящий controller snapshot validated=1, source UNKNOWN, transport CLOSED | Counterexample reproduced |
| NETWORK_VALIDATED / безопасный reconnect без reboot | Source correlation не реализована | BLOCKED |

Нет автоматически исполняемого reconnect/reboot и нет NVS backend. Поэтому
10 000 выдач permit нельзя называть 10 000 восстановлениями сети.

### Production regressions

Фактически выполненная последовательность, общий exit 0,
журнал `/tmp/fr01p2-production-host.log`:

```sh
sh firmware/esp32s3/tests/host/run_t201f.sh
T201C_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_t201c.sh
WIFI_STA_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_sta_service.sh
WIFI_SM_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_link_state.sh
for r in run_wifi_retry run_snapshot run_default_auth run_rpc2 run_https_adapter run run_t104d; do
    RPC2_TEST_SANITIZERS=1 sh "firmware/esp32s3/tests/host/$r.sh"
done
```

PASS: T201-C/D/E, T201-F barrier, STA service, Wi-Fi state/retry, snapshot,
auth helper, RPC2, HTTPS adapter, T104-C/D1. В T104 отрицательные сценарии
намеренно печатают внутренний FAIL; соответствующие HOST_*_PASS и итоговый
exit 0 подтверждают ожидаемое отклонение, а не аппаратный отказ.
Наличие env RPC2_TEST_SANITIZERS не означает, что каждый legacy runner его
использует; ASan/UBSan заявлены для runner/config, где они реально включены.

## ESP-IDF builds и изоляция

Для каждого cwd `experiments/fr01/idf`, `firmware/esp32s3`,
`firmware/esp32s3-diagnostic` выполнены:

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
idf.py reconfigure build size
```

Все три exit 0. Среде сборки требовался разрешённый запуск вне sandbox для
psutil/sysctl; аппаратных команд это не включает. Финальные журналы:
`/tmp/fr01p2-p2-build.log`, `fr01p2-production-build.log`,
`fr01p2-diagnostic-build.log`.

| Target | .bin bytes | size image bytes | DIRAM bytes | compile units |
|---|---:|---:|---:|---:|
| experiments/fr01/idf | 193360 | 193245 | 56371 | 965 |
| firmware/esp32s3 | 204720 | 204601 | 59843 | 976 |
| firmware/esp32s3-diagnostic | 739152 | 739041 | 111299 | 964 |

Новые модули не выделяют heap, не создают task/queue/timer. Record32 bytes,
8 drain slots; host sizeof retry72, drain176 bytes. Это не измерение runtime
heap/stack/WDT ESP32-S3. Compile target вызывает retry с missing ledger → FAULT,
drain остаётся CLOSED; SDK network/storage/restart executor отсутствует.
Существующие sdkconfig/partition tables не менялись. Успешная сборка не доказывает
поведение Flash, bootloader/security state или работу устройства.

После export окружения выполнены:

```sh
python3 experiments/fr01/tests/check_isolation.py
git diff --exit-code 6489edf -- firmware/esp32s3 firmware/esp32s3-diagnostic DahuaWatchC3 DahuaGuardC3
git -C /Users/getapp/esp/esp-idf-v5.5.6 status --short
git diff --check
git status --short --branch
```

PASS: compile_commands, build.ninja и ELF symbols подтверждают присутствие
P2 только в экспериментальном target; production/diagnostic/C3 source diff пуст;
SDK status пуст, whitespace errors отсутствуют. Размеры прежних binaries
совпали с исходными; это не заявление о побайтовой идентичности всего build.
Подсказки flash в выводе idf.py **не исполнялись**.

## Изменения по файлам

| Файлы | Назначение |
|---|---|
| experiments/fr01/tests/run.sh | POSIX grep вместо rg; stderr в проверке; scan error запрещает PASS |
| experiments/fr01/p2/ledger.{c,h} | Формат32 bytes, проверка копий, cooldown/reservation/ACK контракт |
| experiments/fr01/p2/drain.{c,h} | Owner admission/revoke,8 slots, ticket lifetime, sticky BLOCKED |
| p2/tests/LEDGER_ORACLE.md, DRAIN_ORACLE.md | Ожидаемые результаты, зафиксированные до реализации |
| p2/tests/test_ledger.c, test_drain.c, run.sh | Crash/error/boundary/interleaving тесты, ASan/UBSan/TSan/analyzer |
| p2/tests/independent_checks.c, run_independent.sh | Отдельный воспроизводимый reviewer harness |
| experiments/fr01/idf/main/{CMakeLists.txt,main.c} | Компиляция общих P2 TU при закрытом допуске |
| experiments/fr01/tests/check_isolation.py | Проверка P2 symbols/source в новом target и отсутствия в прежних |
| experiments/fr01/README.md, p2/README.md | Команды, границы эксперимента, ссылки |
| docs/FR01_P2_*.md | Архитектура, SDK evidence, verification и отдельный review |
| STATUS.md, TASKS.md, DECISIONS.md | Фактический статус PARTIAL, решения и блокеры |

Пути с префиксом p2/ в таблице относительны experiments/fr01/.
Никакие файлы production/существующего diagnostic/C3 или SDK не изменены.

## Security/code review

[Отдельный агентский проход](FR01_P2_INDEPENDENT_REVIEW.md) выявил P2 defect:
ранний d_error до d_init не был sticky. Сначала добавлен regression, получен
exit134 (`/tmp/fr01p2-early-fault.log`), затем исправлено initialized=true;
повторный независимый harness и sanitizers PASS. Уточнены zero-init contract,
внешний accepted/retired accounting pthread и честное число distinct schedules.
Это отдельный review реализации, **не внешний независимый аудит**.

Финальная самопроверка подтвердила: нет SDK/device/storage calls в P2, secrets
не принимаются и не печатаются, нет unbounded allocations, integers не wrap,
FAULT/BLOCKED не снимаются late ACK/completion. P0/P1 в библиотечном scope не
выявлены. Это не оценка безопасности несуществующих adapters.

Незакрытые архитектурные риски, блокирующие интеграцию:

- NVS success/readback не равен доказанной brownout durability; corruption/replay
  и key provisioning требуют отдельного backend/security решения.
- CRC не MAC; encrypted NVS не обеспечивает freshness старого корректного image.
- nvs_set_str имеет debug value log; HMAC auto key generation может писать eFuse.
  Эти механизмы не активированы; uncontrolled SDK logging не включалось.
- Gate/drain допускает только честный retirement ACK от владельца I/O. Нет
  доказанного cancellation TCP/TLS/RPC или latency доставки owner command.
- esp_restart вызывает синхронные shutdown handlers; общий WCET не доказан.
  Watchdog не подменяет cleanup proof. Executor остаётся BLOCKED.
- Модули ledger/drain пока не составлены в coordinator с доказанной связью
  reserve/drain/reset. Bool proof не источник NETWORK_VALIDATED.
- PRD FR-01 требует reconnect без reboot: запасной reboot вариант не закрывает FR-01.

## NOT RUN / следующий этап

NOT RUN: SDK NVS recovery suite (отдельный backend ещё не выбран/реализован;
power-loss semantics исследованы по pinned source), физические power cuts,
AP off/on, USB, heap/stack/WDT HIL, фактический reboot, provisioning и real secrets.
Не выполнялись flash/NVS/eFuse/security изменения, Dahua/Telegram, push/merge.

Следующий разрешаемый офлайн этап: отдельный NVS adapter harness и SDK recovery
suite; отдельные cancellation/retirement adapters; композиционный oracle.
Параллельный архитектурный блокер — source correlation/recovery без reboot.
Только после этих решений и отдельного аппаратного разрешения — HIL по
[плану](FR01_RECOVERY_HIL_PLAN.md) с [P2 дополнениями](FR01_P2_CONTRACTS.md#hil-readiness-not-run).
