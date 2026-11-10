# T201-G1.1 — допустимость поздних Wi-Fi/IP-событий

2026-10-31. Офлайн-коррекция диагностического controller, не реализация reconnect.
Исходное дерево чистое: lab/t201g1-controller-fault-injection,
4655ef789a0a712422a0fa64241d461999ea1aae. Рабочая ветка:
lab/t201g11-late-wifi-event-guards. SDK v5.5.6,
880a203ae603d08a94d06aa01e0d6761958e5e9e; установленный SDK чист.

## Причина и test-first evidence

Ранее controller_pump безусловно передавал событие observer. O_CONNECTED
устанавливал link=true независимо от started/connecting/disconnecting.
Дополнительно STOP/DISCONNECT не сбрасывали уже установленный link синхронно.
GOT_IP имел позднюю проверку фазы, но CONNECTED её не имел.

Сначала записан [oracle](../firmware/esp32s3-diagnostic/tests/G11_ORACLE.md)
с flags/call counts, затем добавлены S50–S64 в существующий harness. Controller
ещё не менялся. Harness включает настоящий firmware controller.c, не его копию
логики. S50: boot → ARM → JOIN → STOP → CONNECTED.

Фактический запуск до исправления (ASan/UBSan binary /tmp/t201g11-before-test):

```text
G11_S50 started=0 link=1 ip=0 validated=0 fault=0
Assertion failed: (!started&&!state.link&&!state.ip&&!state.validated&&!state.fault),
function main, file test_controller.c, line 35.
BASELINE_EXIT=134
```

Это ожидаемый FAIL теста, не sanitizer finding. Локальный исходный журнал:
/tmp/t201g11-before.log. После исправления тот же S50 прошёл:
started=0 link=0 ip=0 validated=0 fault=0. Тест не ослаблялся.
Аппаратная достижимость последовательности этим не установлена.

## Минимальное изменение

Один owner worker по-прежнему владеет всеми flags. Callback только enqueue;
никаких новых ожиданий, задач, SDK API или выделений памяти нет.
Перед observe вводится phase_allows. Для отклонённого события передаётся
O_IGNORED: существующая default-ветка observer не меняет flags, но учитывает
sequence и сохраняет sticky fault/защиту от переполнения. Исходный record не
изменяется и всегда логируется. Нет подстановки локального attempt в source epoch.

| Вход/фаза | Допустимость / результат |
|---|---|
| CONNECTED | !fault && started && !disconnecting && (connecting || link || validated) |
| GOT_IP | !fault && started && !disconnecting && (connecting || validated) |
| Недопустимый CONNECTED/GOT | Только учёт наблюдения; ни link/IP resurrection, ни SDK snapshot |
| STOP command | link/ip/validated очищены до SDK; успех started=false; ошибка sticky fault |
| DISCONNECT command | link/ip/validated очищены до SDK, disconnecting=true |
| DISCONNECTED | Сброс flags и pending connect/disconnect; не даёт позднему CONNECTED разрешения |
| STOP event | Сброс flags/started/pending; повтор идемпотентен |
| START / LOST | Существующее консервативное очищение; не активируют соединение |
| FAULTED + любое событие | Flags остаются false, fault остаётся true; sequence учтён |
| ACK | Только marker bookkeeping, никогда не разрешение сети или quiescence |

Отдельный TERMINAL_STOPPED не нужен: initialized никогда не сбрасывается,
JOIN после успешного start/stop запрещён; started=false блокирует CONNECT,
а FAULTED блокирует все команды SDK. Проверены повторные JOIN/CONNECT/STOP.
Важен именно успешный STOP: при ошибке stop started может остаться true,
но fault запрещает продолжение. Это не доказательство физического radio-off.

CONNECTED дубликаты допустимы до IP и после snapshot в разрешённой сессии;
link позволяет сохранить такую допустимость после LOST_IP. GOT_IP policy
сохраняет прежнее ограничение connecting/validated. DHCP_STOP/recovery semantics
не расширялись. Events обрабатываются до одной команды в pump, как прежде:
очередной CONNECTED перед STOP может учитываться, но STOP очищает flags в том же
pump; событие, обработанное после STOP, не восстанавливает их.

## Инварианты

- INV-G11-01: started=false после успешного STOP; CONNECTED/GOT не допустимы,
  другие наблюдаемые Wi-Fi/IP события только очищают flags или не меняют их.
- INV-G11-02: fault sticky в observer/execute; late ACK не снимает fault.
- INV-G11-03: DISCONNECT немедленно очищает link/IP; до DISCONNECTED connecting
  запрещён; после DISCONNECTED нет active flags до явного нового CONNECT.
- INV-G11-04: original base/id/event, callback time, sequence сохраняются;
  добавлено phase_allowed. Runner проверяет строку отклонённого CONNECTED в S50.
- INV-G11-05: S58/S59 подтверждают первое подключение и допустимые дубликаты.
- INV-G11-06: source/producer UNKNOWN, attempt_at_delivery остаётся локальным.
- INV-G11-07: transport gate CLOSED, admission/transport API не добавлены.
- INV-G11-08: initialized/boot_used не сбрасываются, повторный init запрещён.

phase_allowed — предварительная проверка логической фазы, не подтверждение
актуальности, успешного snapshot или отсутствия последующей ошибки sequence.
После нового явного CONNECT старое событие всё ещё может попасть в допустимую
фазу. Этот фильтр не решает ABA/source correlation. NETWORK_UNVERIFIED сохраняется;
IP snapshot не означает интернет/Dahua или безопасный transport.

## Матрица новых тестов

F=(started,link,ip,validated,fault); B=calls после boot/ARM/JOIN.
Активная сессия=CONNECT→CONNECTED→GOT. Все строки PASS после исправления.

| S | Сценарий | F | calls−B; connect/stop | Итог |
|---|---|---|---|---|
|50|STOP → late CONNECTED|00000|1; 0/1|FAIL до / PASS после|
|51|Активная → STOP → late GOT|00000|3; 1/1|PASS|
|52|Активная → STOP → CONNECTED → GOT|00000|3; 1/1|PASS|
|53|Активная → DISCONNECT → CONNECTED|10000|3; 1/0|PASS|
|54|Активная → DISCONNECT → GOT|10000|3; 1/0|PASS|
|55|FAULTED → CONNECTED|10001|3; 1/0|PASS|
|56|FAULTED → GOT|10001|3; 1/0|PASS|
|57|FAULTED → ACK|10001|3; 1/0|PASS|
|58|Допустимые дубликаты CONNECTED до/после IP|11110|2; 1/0|PASS|
|59|Первый CONNECT → CONNECTED → GOT|11110|2; 1/0|PASS|
|60|STOP во время pending CONNECT + late CONNECTED/GOT|00000|2; 1/1|PASS|
|61|Ошибка stop + late CONNECTED/GOT|10001|3; 1/1|PASS|
|62|STOP → duplicate STOP event ×2|00000|3; 1/1|PASS|
|63|STOP → LOST_IP|00000|3; 1/1|PASS|
|64|STOP → CONNECT/JOIN/STOP commands|00000|3; 1/1|PASS|

S53/54 дополнительно: DISCONNECTED→late CONNECTED/GOT не меняют flags и calls;
новый явный CONNECT→CONNECTED→GOT допустим (11110, calls−B=5, connect=2).
S55–57/61 используют настоящие SDK error paths; повторные команды без calls.
Каждая доставленная запись увеличивает sequence, если счётчик не насыщен.
После STOP/DISCONNECT flags проверяются и до последующего события.

## Фактически выполненные команды

Из корня проекта; все ниже exit 0, кроме отдельно обозначенного исходного S50.

```sh
# До controller fix: компиляция нового теста с прежним реальным controller
cc -std=c11 -D_DARWIN_C_SOURCE -g -O1 -Wall -Wextra -Werror -pedantic -pthread \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Ifirmware/esp32s3-diagnostic/tests/controller_host/stubs \
  firmware/esp32s3-diagnostic/tests/controller_host/test_controller.c \
  firmware/esp32s3-diagnostic/tests/controller_host/sdk_stubs.c \
  firmware/esp32s3-diagnostic/main/observer.c -o /tmp/t201g11-before-test
/tmp/t201g11-before-test 50 # ожидаемый exit 134 до исправления

# После fix
sh firmware/esp32s3-diagnostic/tests/controller_host/run.sh
T201G_TSAN=1 sh firmware/esp32s3-diagnostic/tests/run.sh
sh firmware/esp32s3/tests/host/run_t201f.sh
T201C_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_t201c.sh
WIFI_STA_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_sta_service.sh
WIFI_SM_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_link_state.sh
for runner in run_wifi_retry run_snapshot run_default_auth run_rpc2 run_https_adapter run run_t104d; do
  RPC2_TEST_SANITIZERS=1 sh "firmware/esp32s3/tests/host/$runner.sh"
done
git diff --check
```

| Проверка | Результат |
|---|---|
| Controller ASan + UBSan | PASS, 49 process-isolated сценариев (34 прежних +15) |
| Controller TSan | PASS, отдельная сборка thread sanitizer; pthread producers/counter |
| Observer ASan/UBSan | PASS 120000 событий |
| Gate ASan/UBSan и отдельно TSan | PASS 10000 admission/close iterations |
| Clang Analyzer | PASS, controller/observer/gate без диагностик |
| T201-F ACK-only | PASS обнаружения сохранённого контрпримера; barrier НЕ признан безопасным |
| T201-C/D/E, STA, state machine, retry | PASS |
| Snapshot, auth/MD5, RPC2, HTTPS | PASS |
| T104-C/D1 | PASS runners; внутренние FAIL от injected OOM/corruption ожидаемы |
| Устройство/FreeRTOS/radio | BLOCKED, не выполнялось |

Controller stress по-прежнему S39=20000 событий, S40=конкурентные callback/input/
owner; ASan не считается race detector. TSan не моделирует FreeRTOS SMP или SDK.
Локальные временные логи: /tmp/t201g11-controller.log,
/tmp/t201g11-final-host.log, /tmp/t201g11-regressions.log.
Результаты stdout и stderr controller проверяются на утечку synthetic fixture
strings. Это не доказательство отсутствия всех копий секретов в RAM.

## Сборки, конфигурация и изоляция

Для КАЖДОГО target из его каталога выполнено:

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
idf.py reconfigure build size
```

| Образ | Предыдущий .bin | Новый .bin | Разница | size image / DIRAM |
|---|---:|---:|---:|---:|
| Diagnostic |738992|739152|+160|739041 / 111299|
| Production |204720|204720|0|204601 / 59843|

Оба reconfigure/build/size PASS. Логи /tmp/t201g11-diagnostic-build.log,
/tmp/t201g11-production-build.log. Printed SDK flash suggestions не выполнялись.
Binary partition decode: NVS @0x9000 24K, PHY @0xf000 4K, factory @0x10000 1MiB;
diagnostic free30%, production free80%. Target S3, flash16MB, PSRAM disabled,
PHY calibration persistence disabled; input stack4096, owner3584,
interrupt WDT300ms, task WDT5s. Конфигурация не менялась.

Нет новых persistent state/buffers; queue32 record/queue4 command сохранены.
Новый enum value не меняет размер record; DIRAM совпадает с G1. Heap peak/stack
high-watermark и физическая Flash/security configuration остаются UNKNOWN.

Проверены compile_commands.json (976 production units), build.ninja:
нет esp32s3-diagnostic. xtensa-esp32s3-elf-nm production ELF: нет controller_boot,
controller_pump, phase_allows, DIAG_MARKER, observe. Production/C3 source diff пуст;
production app_main, lifecycle_used/connect_used сохранены. Проверялся результат
повторной сборки, а не только ранее существовавший ELF.

## Файлы, review и дальнейшие границы

Изменены diagnostic main/controller.c/.h, main/observer.h,
tests/controller_host/test_controller.c и run.sh; добавлен tests/G11_ORACLE.md.
observer.c, app_main, SDK stubs и production тесты не менялись. Добавлены этот
отчёт и T201G11_SECURITY_REVIEW.md; обновлены STATUS/TASKS/DECISIONS/diagnostic README.

[Отдельный проход review](T201G11_SECURITY_REVIEW.md), не внешний аудит.
[HIL-план](T201G_HIL_EXECUTION_PLAN.md) остаётся обязательным до любых аппаратных
действий. Для G1.1 в будущем добавить наблюдение STOP/DISCONNECT и последующих
SDK событий: phase_allowed=0 для недопустимых positive events, flags=false,
исходные base/id/time видны, gate=CLOSED. Отсутствие late events на плате не
доказывает невозможность порядка. Искусственная инъекция остаётся на host.

Офлайн-приёмка G1.1 завершена. T-201/production reconnect не завершены.
Нет USB, flash, сети, Dahua, реальных credentials, eFuse, push/merge.
