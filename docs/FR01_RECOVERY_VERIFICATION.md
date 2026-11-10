# FR-01 — фактическая проверка и статус PARTIAL

2026-11-02. Исходный HEAD f2a260c269ec8188c6d743013bdcfe44cbc71e2b,
ветка lab/fr01-recovery-proof. Architecture/oracle commit b388b95 выполнен
до реализации; implementation/test commit fde3b77.
[Доказательные обязательства](FR01_RECOVERY_ARCHITECTURE.md).

## Главный результат

FR-01 **не реализована полностью**. Проверены границы public SDK и создана
минимальная исполняемая политика бюджета варианта C; production integration,
реальный reboot, credentials/ledger backend, сетевой validation/gate adapter
не реализованы. Это PARTIAL, аппаратный recovery NOT VERIFIED.
Не интерпретировать SAFE_OFFLINE как успешный автоматический reconnect.

Новый контрпример использует именно firmware/esp32s3-diagnostic/main/controller.c,
а не второй автомат. SDK stubs прежние, не изменены:

```text
COUNTEREXAMPLE actual G1.1: old GOT created -> DISCONNECT -> ACK -> CONNECT2 -> old GOT -> snapshot validated=1; source UNKNOWN; firmware gate CLOSED
FR01_CONTROLLER_COUNTEREXAMPLE_PASS: phase eligibility is not provenance
```

old GOT создан до DISCONNECT и задержан тестовым scheduler до второго CONNECT.
Он содержит только публичные поля; origin metadata не добавляется controller.
Stub возвращает тот же актуальный snapshot. Проверено, что state.validated=true;
после STOP такие же late IP/CONNECTED не восстанавливают flags.

Это ожидаемое воспроизведение **недостаточности** сочетания phase+ACK+snapshot.
Не баг transport текущей диагностики: она правильно сохраняет CLOSED и UNKNOWN.
Не доказательство аппаратной достижимости этой перестановки. Истории «новый GOT»
и «старый GOT с тем же payload» дают одинаковый доступный input: один лишь
детерминированный фильтр этих полей не может различить их. Нужна дополнительная
доказанная source/producer/reset граница, а не ещё одна проверка равенства IP.

## Реализация и её реальные границы

experiments/fr01/recovery_policy.c/.h — C11 owner-only policy, общий для host и
нового отдельного ESP-IDF compile target. Не используется existing controller,
чтобы не смешать операторский инструмент с автоматическим reboot. Policy не
копирует его Wi-Fi логику: она принимает абстрактные результаты, считает бюджет
и выдаёт только PERSIST/CONNECT/REBOOT intent.

- Шесть permits максимум при неизменном доверенном ledger backend; ни автоматического
  rearm, ни refill после GOT/ACK. Повтор init того же объекта запрещён.
- Запрос записи consumed+1 до CONNECT; ошибка/тайм-аут записи2s → SAFE_OFFLINE.
- Delay5/10/20/40/80/160s с jitter0..25%, <=300s. RNG sample внешний, modulo bias
  допустим только для распределения задержки, криптографических гарантий нет.
- CONNECT permit один на boot, ожидание подтверждения API и IP30s. GOT/CONNECTED
  дают только IP_UNVERIFIED; даже успешный snapshot не поднимает gate.
- Loss/no AP/timeout → RECOVERING, flags сброшены; drain deadline5s. Только
  DRAIN_OK и оставшийся budget дают один REBOOT intent. SDK error/auth/stop/
  queue loss/clock regression/overflow → SAFE_OFFLINE.
- Новый struct в тесте моделирует boot и сохранённый consumed. Это не реализованный
  esp_restart и не доказательство RTC/NVS crash consistency. trusted/ACK — контракт
  будущего backend; нельзя считать их истинность доказанной через bool mock.
- Нет NETWORK_VALIDATED, transport-open API, I/O, NVS, credentials, heap allocation
  или новых tasks в policy. Memory safety ограничена этим модулем.

Все принятые ограничения заданы в [oracle](../experiments/fr01/tests/ORACLE.md).
Самостоятельно написанные тесты не являются независимым внешним доказательством.

## Матрица обязательных сценариев

PASS относится к указанному проверенному scope; «HIL NOT RUN» — каждый новый
аппаратный сценарий FR-01. Старый T201H не подменяет повторную приёмку.

| № | Сценарий | Host evidence и результат | FR-01 сеть/HIL |
|---|---|---|---|
|1|Первое DHCP|G1.1 S59 PASS snapshot; новая policy только IP_UNVERIFIED PASS|NETWORK_VALIDATED NOT RUN|
|2|Неверный пароль|Policy AUTH_FAILURE terminal PASS|Реальная WPA/auth reason mapping NOT RUN|
|3|AP отсутствует при boot|NO_AP→recovery/budget PASS|Scan/association NOT RUN|
|4|AP loss в CONNECTING|Policy loss permutations PASS; старый service regression PASS|NOT RUN|
|5|AP loss после IP|Policy observed IP→loss flags clear PASS|После доказанного NETWORK_VALIDATED NOT RUN|
|6|AP вернулась|Новый simulated boot получает очередной permit при budget PASS|Автоматическое подключение/transport restore NOT RUN|
|7|Тот же IP|Real-controller counterexample + F same-IP model PASS обнаружения неоднозначности|Корреляция DHCP NOT VERIFIED|
|8|Другой IP|Прежний service ip_changed regression PASS; policy IP не использует|Новое DHCP/recovery NOT RUN|
|9|Старый GOT после новой попытки|Новый real-controller counterexample PASS; наивное source proof FAIL|Достижимость на hardware NOT RUN|
|10|GOT после STOP|S51/S52 и новый counterexample tail PASS|NOT RUN|
|11|Поздний LOST после нового подключения|Старый F tagged model PASS, policy conservative loss PASS|Public SDK provenance NOT VERIFIED|
|12|Дубликаты|G1.1 S58 и policy duplicates PASS, нет budget refill|NOT RUN|
|13|Перестановка доставки|6 порядков positive/loss ×20000 policy runs PASS|Scheduler соответствие NOT VERIFIED|
|14|Разные tasks/cores|Existing controller callback/input/worker pthread TSan PASS|FreeRTOS dual-core NOT RUN; policy owner-only|
|15|Queue overflow|Existing S35/S36/S40 и policy CRITICAL_ERROR PASS|SDK internal hidden post loss NOT VERIFIED|
|16|connect/stop failure|Existing real-controller S20/S22/S61 PASS; policy error/drain failure PASS|Physical radio-off NOT RUN|
|17|DHCP/error/timeout|Existing S23/S32 и policy deadline exact edge PASS|Real DHCP failure NOT RUN|
|18|Долгое отсутствие Wi-Fi|Бюджет6/exhaustion, bounded backoff PASS|Liveness после исчерпания НЕ реализована|
|19|Reset во время recovery|Commit-before-permit crash order / missing ledger PASS contract test|RTC/NVS retention, esp_restart/shutdown NOT RUN|
|20|Нет ложного gate open|Новый модуль не имеет open API; existing diagnostic CLOSED; concurrent host gate tests PASS|Работающий admission/cancel/validated gate NOT RUN|

Обязательная полная матрица FR-01 не зелёная: network recovery и HIL отсутствуют.
Не отмечать требование IMPLEMENTED на основании зелёных policy tests.

## Фактические команды и результаты

Из корня репозитория, если не указано другое. Все перечисленные процессы exit0.

```sh
sh experiments/fr01/tests/run.sh
T201G_TSAN=1 sh firmware/esp32s3-diagnostic/tests/run.sh
sh firmware/esp32s3/tests/host/run_t201f.sh
T201C_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_t201c.sh
WIFI_STA_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_sta_service.sh
WIFI_SM_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_link_state.sh
for runner in run_wifi_retry run_snapshot run_default_auth run_rpc2 run_https_adapter run run_t104d; do
  RPC2_TEST_SANITIZERS=1 sh "firmware/esp32s3/tests/host/$runner.sh"
done
```

- Новый runner: ASan/UBSan policy + actual-controller counterexample, Clang Analyzer
  policy без диагностик. 9 групп, 6 interleavings,20000 simulated boots (НЕ recoveries),
  в каждом stress run9 event steps после setup: >=180000 steps, constant memory.
  sizeof(fr01_policy)=40 на host. Нет заявления о Wi-Fi heap/leak freedom.
- Existing diagnostic runner: observer120000, gate10000, controller49 сценариев;
  ASan/UBSan и отдельные TSan gate/controller PASS. Clang controller/observer/gate
  без диагностик. TSan новой policy N/A: API строго single owner; многопоточность
  будущего adapter не реализована. Нельзя выдать ASan за race detection.
- F: ACK-only false ONLINE контрпример сохранён; 3000 strong tagged model recoveries
  по-прежнему PASS как условная модель, не public API proof.
- Все перечисленные production host regressions PASS. Вложенные T104 FAIL при
  injected OOM/corruption ожидаются oracle; итоговые runners exit0.
- git diff --check PASS. Production/diagnostic/C3 исходники не изменены.

Логи локальные временные: /tmp/fr01-policy-tests.log,
/tmp/fr01-controller-regressions.log, /tmp/fr01-production-regressions.log.
Синтетические fixture строки не попали в stdout counterexample. Сырые hardware
данные/credentials не читались и не публиковались.

Инструменты: Apple clang15.0.0 (clang-1500.1.0.2.5), host x86_64-apple-darwin22.6.0;
ESP-IDF5.5.6; xtensa-esp-elf-gcc14.2.0 (crosstool-NG esp-14.2.0_20260121).

## Компиляция и изоляция

После export, в каждом из двух прежних S3 каталогов выполнено
idf.py reconfigure build size. Для нового experiments/fr01/idf:

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
idf.py -DIDF_TARGET=esp32s3 reconfigure build size
# Из корня после трёх сборок:
python3 experiments/fr01/tests/check_isolation.py
```

| Target | bin bytes | size image | DIRAM | units |
|---|---:|---:|---:|---:|
| Новый policy compile check |192496|192373|56371|963|
| Прежний diagnostic |739152|739041|111299|964|
| Прежний S3 |204720|204601|59843|976|

Новый target действительно компилирует тот же recovery_policy.c; его ELF содержит
fr01_policy_init/step. Два прежних graph/compile_commands/ELF его не содержат.
Production дополнительно не содержит controller_boot/pump/DIAG_MARKER/observe.
Это автоматически проверено check_isolation.py, не предположение по каталогу.

Новый target: S3,16MB flash, PSRAM disabled, PHY persistence disabled;
partition decode: NVS24K@0x9000, PHY4K@0xf000, factory1MiB@0x10000.
Наличие NVS partition не равно выполненной записи. Wi-Fi/RTC/NVS/restart adapter
не добавлен и не вызывается; app_main остаётся offline на untrusted ledger.
Логи /tmp/fr01-policy-build.log, /tmp/fr01-diagnostic-build.log,
/tmp/fr01-production-build.log, /tmp/fr01-isolation.log. Подсказки flash,
печатавшиеся idf.py, не исполнялись.

## Git diff, безопасность и следующий этап

Коммиты разделяют архитектуру/oracle, реализацию/test, результаты/review/HIL.
Изменения: новый experiments/fr01 (policy, tests, compile-only IDF project,
README), четыре FR01 документа и записи STATUS/TASKS/DECISIONS.
Существующие firmware sources/config, production latches, RPC2/HTTPS и SDK не менялись.

[Security review](FR01_RECOVERY_SECURITY_REVIEW.md).
[План подготовки и HIL](FR01_RECOVERY_HIL_PLAN.md).
Следующий технический этап — закрыть контракт source/reset и backend/transport
proof obligations; затем отдельная тестовая S3, isolated AP и аппаратная приёмка.
Рабочую S3 не открывали через USB и не сбрасывали, Wi-Fi/Dahua не использовались.
Никаких Flash/NVS/eFuse/provisioning изменений, push/merge нет.
