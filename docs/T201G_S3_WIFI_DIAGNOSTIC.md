# T201-G — самостоятельная диагностическая прошивка

2026-10-31. База 4cb1878ade133218b8d040bb212e25b21d64aa43.
SDK v5.5.6 / 880a203ae603d08a94d06aa01e0d6761958e5e9e.
Статус: диагностический offline target; HIL BLOCKED. Не production reconnect.

## SDK и изоляция

Гарантии и точные локальные SDK references сохранены в отчётах T201-D/E/F:
esp_event.c:642–740 dispatch, :887–950 unregister, :955–1040 post;
esp_netif_lwip.c:1435–1499 DHCP GOT, :1503–1569 LOST timer, :1860–1911 down.
ACK не исключает публикацию старого события позже. Источник и время рождения
события неизвестны; controller attempt при доставке не source epoch.

Отдельный каталог firmware/esp32s3-diagnostic, собственные CMakeLists, sdkconfig,
app_main. main component компилирует только main.c и observer.c этого проекта.
Production CMake не ссылается на diagnostic каталог. Experimental gate только
host, не входит даже в diagnostic binary. Production binary/настройки не менялись.
Target esp32s3, flash 16MB, стандартная single-app partition table (не OTA),
PSRAM не включена. Это конфигурация сборки, не проверка характеристик платы.

## Архитектура и состояния

Event loop callback → static queue 32 records → app_main worker.
UART input task (4096 stack) → static queue 4 команды по 112 байт → тот же worker.
Только worker вызывает Wi-Fi APIs и меняет observer. Callback не блокируется,
копирует metadata; потеря queue записи повышает saturating atomic counter.
Worker видит потерю и выставляет sticky FAULTED. Payload Wi-Fi не логируется.

Отдельные признаки link, ip observed, validated snapshot и fault:
CONNECTED устанавливает WIFI_LINK_UP; GOT_IP — IP_OBSERVED; get_ip_info +
is_netif_up + nonzero IPv4 — только IP_VALIDATED snapshot. Summary остаётся
NETWORK_UNVERIFIED, никогда не обещает source correlation или интернет.
Loss сбрасывает признаки. O_ERROR/sequence UINT32_MAX → FAULTED.
Transport постоянно CLOSED, так что delayed loss/IP не разрешают сетевые операции.

Запись содержит worker sequence, callback monotonic timestamp, base/id,
callback task handle/core, attempt_at_delivery, flags/state, elapsed от connect.
Истинный producer/time=UNKNOWN. Elapsed при позднем событии может относиться
не к его попытке, это измерение наблюдения, не доказательство DHCP latency.
Нет SSID/password/MAC/raw packet/IPv4 в printf. API rc и времена регистрации
callbacks фиксируются. Unregister в этой версии не вызывается: targets живут до
reboot; поэтому лога фиктивного удаления нет. На ошибке cleanup не производится.

Сценарии оператора описаны в README diagnostic target. До ARM+JOIN радио off;
JOIN только start, CONNECT отдельно. Автоматических reconnect и аппаратных
инъекций нет. DHCP_STOP предназначен для terminal diagnostic сценария.

## RAM-only и секреты

wifi_init_config.nvs_enable=0, WIFI_STORAGE_RAM перед set_config, WPA2 минимум,
PMF capable. PHY calibration persistence выключено в sdkconfig.defaults и фактической конфигурации.
nvs_flash_init/erase/set APIs не вызываются. Входные временные cfg,
SSID/password и локальные command buffers затираются. FreeRTOS queue storage
может удерживать копию команды до перезаписи: это RAM, не persistent storage;
использовать только синтетические тестовые данные. Реальные credentials запрещены.
Ошибки аппаратного init helper могут вызвать SDK assert; это fail-stop diagnostic,
не обещание production-grade recovery. Никаких Dahua/RPC2/Telegram клиентов нет.

## Transport gate

Исследованы два пути:
1. Owner queue: admit/close/complete обрабатывает один worker; линейризация при
   обработке команды, а не enqueue. Требуется bounded очередь и запрет при overflow.
2. Host mutex prototype tests/gate.c: admission одновременно проверяет open и
   увеличивает active под mutex. Close меняет open под тем же mutex. Complete
   проверяет live/epoch ticket и уменьшает active под mutex. Reopen разрешён
   только при active=0, увеличивает epoch; переполнение epoch запрещает reopen.

Ticket принадлежит одному вызывающему, не копируется и не используется для
параллельных operations. Это обязательный контракт прототипа. Проверены два
порядка admit/close, удержание операции, запрет reopen до completion, duplicate
old completion после reopen и настоящие pthread admission/close гонки.
Mutex может ждать: не переносить его непосредственно в event callback.
Firmware не включает этот gate; постоянно закрытый gate — явный blocker
сетевых операций до FreeRTOS-specific nonblocking revoke/cancel дизайна.
ThreadSanitizer проверяет host pthread, не FreeRTOS и не радио.

## Матрица ожидаемых исходов и evidence

Oracle записан до кода в tests/ORACLE.md. Существующие T201-F counterexample
и T201-C/D/E fault tests повторно выполнены, не объявляются тестами нового driver.

| № задания | Ожидаемый исход | Фактически проверено / предел |
| --- | --- | --- |
| 1 | IP observed, transport закрыт | observer host PASS |
| 2 | Новое наблюдение без source guarantee | observer цикл; реальные reconnect HIL BLOCKED |
| 3 | Loss сбрасывает flags | observer PASS |
| 4–5 | ACK/старый IP не открывает transport | observer и сохранённый F counterexample; firmware gate постоянно off |
| 6–7 | Same/new IP не доказывает epoch | observer не использует адрес; SDK snapshot HIL BLOCKED |
| 8–9 | Late/duplicate loss безопасны | observer PASS |
| 10–11 | Ошибки SDK → fault | generic observer error; существующий STA mock PASS, новый controller API injection BLOCKED |
| 12 | 30 s deadline → fault | путь firmware подготовлен; actual scheduling HIL BLOCKED |
| 13–14 | Queue loss → fault и счётчик | реализация подготовлена; ESP-IDF queue stress HIL BLOCKED |
| 15 | Sequence без wrap | UINT32_MAX test PASS |
| 16 | Admission/close линейризованы | host mutex ASan/UBSan/TSan PASS |
| 17 | Старый completion не затрагивает новый epoch | host PASS, ticket ownership contract |
| 18 | ACK не открывает gate даже при отсутствии | observer ACK PASS; runtime ACK timeout 5 s подготовлен, отдельный host controller test BLOCKED |
| 19 | Не повторять частичный cleanup | diagnostic не делает destructive cleanup; инъекция нового cleanup BLOCKED |
| 20 | Один init/start, stop без повторного free | код controller; полный controller host lifecycle BLOCKED |

Observer стресс: 120000 событий (20000 циклов). Gate: 10000 worker admissions
против 10000 close/reopen циклов. Не выдавать этот набор за полное покрытие
FreeRTOS/controller или hardware. Полная матрица controller требует host stubs.

## Выполненные команды

`sh firmware/esp32s3-diagnostic/tests/run.sh`: observer/gate ASan+UBSan, Clang.
`cc -std=c11 -pthread -fsanitize=thread firmware/esp32s3-diagnostic/tests/gate.c
-o /tmp/t201g-gate-tsan` и запуск: exit 0, TSan diagnostics отсутствуют.
T201-F runner, T201-C/D/E ASan, STA ASan, state machine ASan, retry,
RPC2 ASan, HTTPS, snapshot, MD5, T104-C/D1: все exit 0;
лог /tmp/t201g-regression.log. Негативные T104 FAIL внутри runner ожидаемы.
Команда сборки diagnostic описана README; результат см. STATUS.
Успешная сборка не является аппаратной приёмкой.


## Итог сборки и изоляция

`idf.py reconfigure build size` успешно; после изменения ACK timeout дополнительно
`idf.py build size` exit 0. Финальный bin 756896 bytes (0xb8ca0), size image
756785 bytes, DIRAM 110779/341760, factory free 28%. Логи /tmp/t201g-build.log
и /tmp/t201g-final-build.log. SDK не изменён.
Офлайн gen_esp32part.py: nvs @0x9000 24K, phy_init @0xf000 4K,
factory @0x10000 1MiB. Наличие NVS partition не означает запись credentials.
Bootloader 0x4ff0; boot/table/app не записывались на устройство.
Production compile_commands.json не содержит diagnostic/barrier sources;
xtensa-esp32s3-elf-nm production ELF не содержит observe/DIAG_MARKER/diag_input.
Production source/config diff пуст. Это проверка изоляции, не HIL.

Файлы: новый standalone target CMake/sdkconfig.defaults/main.c/observer.c/.h,
README и tests/ORACLE.md/test.c/gate.c/run.sh; три отчёта T201-G и обновлённые
STATUS/TASKS/DECISIONS. Status: IN_PROGRESS до полного controller host harness,
аппаратная приёмка BLOCKED до отдельного разрешения.
