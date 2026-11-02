# FR-01/P2 — хранение credentials/ledger и граница restart

2026-11-02. Независимый от реализации P2 проход по установленным исходникам:
ESP-IDF v5.5.6, HEAD 880a203ae603d08a94d06aa01e0d6761958e5e9e.
Пути SDK ниже относительно `/Users/getapp/esp/esp-idf-v5.5.6`.
Это code/document research, не аппаратный аудит и не испытание NVS на плате.
Никакие API устройства, provision/eFuse/Flash/NVS или сеть не вызывались.

## Вывод и выбор границ

Для небольшого recovery ledger применим кандидат **один versioned NVS blob**
в отдельной application-owned области с reserve-before-action. NVS имеет
публично описанное восстановление после power loss и версионирование blob,
но не предоставляет транзакцию нескольких keys, общий доверенный clock или
защиту от восстановления старого корректного Flash image.

Для credentials NVS encryption применима только после отдельного решения о
provisioning/key ownership и security state. Включать её автоматически здесь
нельзя: HMAC key generation path способен записывать eFuse. Существующие
WIFI_STORAGE_RAM и nvs_enable=0 не меняются. Наличие раздела NVS в partition
не означает, что приложение уже сохраняет конфигурацию.

Временный дефицит бюджета и недоступность AP должны быть отдельны от повреждения
хранилища/cleanup fault. Первый случай допускает автоматический выход по
консервативному cooldown; второй не должен автоматически форматировать NVS или
сбрасывать safety counters. Для rate limit не следует доверять сохранённому
esp_timer uptime как абсолютному времени следующего boot.

## Реальные гарантии NVS v5.5.6

| Свойство | Источник, функция/строки | Что подтверждено / ограничение |
|---|---|---|
| Публичный commit contract | `components/nvs_flash/include/nvs.h:562–577`, nvs_commit | После set требуется commit; ошибка не даёт разрешения сетевой операции |
| Реализация commit именно этой версии | `components/nvs_flash/src/nvs_api.cpp:414–423`; `components/nvs_flash/src/nvs_handle_simple.cpp:101–105` | commit сейчас no-op после проверки handle; фактическая запись происходит в set. Нельзя считать crash-before-commit автоматически означающим «нового значения нет» |
| Blob write | `components/nvs_flash/src/nvs_storage.cpp:273–357`, Storage::writeMultiPageBlob | Сначала BLOB_DATA chunks, затем BLOB_IDX; новый index не является отдельным application transaction |
| Update version | `components/nvs_flash/src/nvs_storage.cpp:483–511`, Storage::writeItem | Toggle VER_0/VER_1 и запись нового blob; две версии — внутренняя организация, не монотонный anti-rollback counter |
| Старое значение | `components/nvs_flash/src/nvs_storage.cpp:546–561` | Предыдущий blob удаляется после успешной записи нового. При flash error удаления возвращается REMOVE_FAILED |
| Ambiguous error | `components/nvs_flash/include/nvs.h:340–343`, ESP_ERR_NVS_REMOVE_FAILED | Ошибка может сопровождаться уже записанным новым значением, завершение update возможно после re-init. Нельзя превращать любой error в «ничего не сохранилось» |
| API serialisation | `components/nvs_flash/src/nvs_api.cpp:414–423,438–447`, Lock | Сериализация отдельных API вызовов; не атомарный набор set нескольких keys |
| CRC | `components/nvs_flash/src/nvs_page.cpp:69,214–224,280,384–386` | Проверки заголовка/данных на повреждение; CRC не аутентификация и не anti-rollback |
| Power loss | `docs/en/api-reference/storage/nvs_flash.rst:103–105,202–223` | Документация описывает восстановление и возможную потерю пары, которую записывали; page move/erase завершается при следующем boot. Это не HIL PASS на конкретной Flash |
| Wear | `docs/en/api-reference/storage/nvs_flash.rst:20–22,202–223`; `components/nvs_flash/src/nvs_storage.cpp:486–491` | Append/old invalidate, page compaction; одинаковый blob не переписывается. Есть wear levelling, но ресурс не бесконечен |
| Host recovery tests SDK | `components/nvs_flash/host_test/nvs_host_test/main/test_nvs.cpp:2107,2161,2444,3151,3182` | Есть SDK tests для power-off при blob/page operations. В текущем исследовании не запускались: NOT RUN |

Частичная запись до возвращения API — состояние UNKNOWN: после reboot может
оказаться старая либо новая допустимая версия или ошибка чтения/валидации.
Действие разрешается только после успешных set+commit и проверки application
payload. Дополнительный readback проверяет видимость значения в текущем запуске,
но сам по себе не доказывает устойчивость к brownout/последующий replay Flash.

Ошибки flash, init, NO_FREE_PAGES, NEW_VERSION_FOUND, invalid blob НЕ дают
разрешения выполнить привычный пример `erase + init`. В рабочем проекте это
может уничтожить полезную конфигурацию и возобновить бюджет с нуля.

## Проверяемый контракт будущего ledger backend

1. Один writer, фиксированный максимальный размер, явный byte order/schema.
   Один blob содержит связанные поля generation, policy version, retry class,
   reservation/sequence и checksum; сохранение этих полей отдельными NVS keys
   без внешнего протокола не считается атомарным.
2. Load проверяет размер, schema, диапазоны, checksum и согласованность полей.
   Ошибка отличается от отсутствия ещё не provisioned конфигурации. Тестовый
   CRC защищает только от случайной порчи; против атакующего нужен другой threat model.
3. Reserve составляет новую запись и вызывает set_blob+commit. До обоих успешных
   результатов — никаких connect/reboot permits. SDK error не маскируется wipe/reinit.
4. Crash до ACK: разрешения действия ещё нет; новая запись всё же могла сохраниться.
   Crash после ACK до действия безопасно расходует лишний слот. На reboot load
   определяет сохранённое состояние; старый in-RAM ack/указатель не используется.
5. При повреждении нельзя молча выбрать более старую запись и тем самым вернуть
   права, если контракт двухслотового journal не доказал, что старое значение —
   допустимый pre-commit outcome. `max(valid_sequence)` не является anti-rollback.
6. Rate safety независимо требует полный conservative cooldown после неизвестного
   boot. Сохранённый monotonic uptime нельзя вычитать из uptime другого boot.
   RTC_NOINIT timestamp не превращается в часы, работающие при отключённом питании.
7. AP outage/budget cooldown истекает автоматически в стабильном boot без AP,
   после чего разрешается новая ограниченная проверка. Но corrupt ledger/storage
   fault требует восстановления storage/provisioning по явному контракту, а не
   автоматического refill на GOT_IP.
8. Если нужен достоверный elapsed time через полное отключение питания или защита
   от attacker replay, нужен внешний доверенный источник/защищённый monotonic
   storage. NVS+CRC и обычный RTC RAM этого не дают. eFuse не подходит как
   бесконечно обновляемый retry counter; его не меняли.

Это кандидат для отдельного adapter. Host journal, моделирующий tear/commit,
может проверить application ordering, но не подменяет доказательство физического
NVS backend или atomic erase/write Flash. В этой задаче новый NVS backend не
активирован на устройстве.

## Credentials: варианты и риски

| Механизм | Reboot/power loss | Security / решение |
|---|---|---|
| Обычная RAM + WIFI_STORAGE_RAM | Не переживает новый boot; текущая диагностика требует нового JOIN | Нет persistence writes, но копии в libc/SDK/queue RAM могут сохраняться до перезаписи. Не даёт автоматическое recovery после reboot |
| RTC_NOINIT | SDK attribute сохраняет после restart/deep sleep; не гарантирует power-loss сохранность | Не encrypted secret vault; нужен schema/checksum/reset-reason validation; secrets могут быть доступны RAM dump. Использовать лишь как необязательную optimization/hint, не источник permit |
| Plain application NVS | Persistent, documented power-loss recovery | Утечка при чтении Flash; defaults старого устройства нельзя считать безопасными. Для реальных secrets отклоняется без согласованного профиля |
| Encrypted NVS с Flash Encryption key partition | Persistent; NVS crash semantics остаются | Требует key partition/Flash Encryption/provisioning. Новые eFuse/security действия запрещены текущим этапом |
| Encrypted NVS с HMAC peripheral | S3 поддерживает HMAC; runtime derivation XTS keys | Требует HMAC eFuse key. Auto-generation path может прожечь eFuse; нельзя просто включить config и вызвать init |
| Read-only provisioned partition | Persistent, мало update wear | Нужны защита образа, key provisioning, ротация и контроль доступа; вшивать секреты в Git/image development запрещено |
| Filesystem (FAT/SPIFFS) | Persistent, но более сложный crash protocol | Не выбран для маленького ledger/credentials; подробности ниже |

Источники: `components/esp_wifi/include/esp_wifi.h:1108–1119` — default storage
WIFI_STORAGE_FLASH, поэтому RAM storage надо устанавливать явно; исходный
контроллер это делает. `components/esp_common/include/esp_attr.h:100–103` —
RTC_NOINIT; `components/esp_system/ld/esp32s3/sections.ld.in:89–105` — NOLOAD.
`components/soc/esp32s3/include/soc/soc_caps.h:71` — SOC_HMAC_SUPPORTED.

NVS encryption: `docs/en/api-reference/storage/nvs_encryption.rst:11,22–39`
описывает XTS-AES и Flash Encryption key partition; `:113–135` — HMAC/eFuse
вариант. Реальный код `components/nvs_sec_provider/nvs_sec_provider.c:156–195`,
`generate_keys_hmac`, при отсутствии ключа вызывает `esp_efuse_write_key` на строке 181.
Это конкретная причина не включать механизм автоматически.

Ни CRC, ни обычная NVS encryption не дают freshness старого корректного образа.
Документация `docs/en/api-reference/storage/nvs_flash.rst:103` отдельно допускает erase attack. Replay старого
image с теми же ciphertext и адресами нельзя обнаружить только сравнением тех
же сохранённых bytes и ключом. Это вывод из отсутствия внешнего свежего якоря,
а не заявление об аппаратном проведении replay attack.

**Логирование:** `components/nvs_flash/src/nvs_api.cpp:426–435`, nvs_set_str,
содержит debug log с key и value. nvs_set_blob:438–447 печатает key/length, не
payload, но это не общая гарантия отсутствия утечек SDK. Будущий secret backend
должен запрещать uncontrolled SDK debug logs, использовать нейтральные key names,
не логировать serialize buffers, не сохранять данные в crash/test артефактах.
Следует раздельно владеть credentials и ledger: budget updates не должны
перезаписывать passwords; ротация конфигурации — отдельный versioned контракт.

## Filesystem и износ

- FATFS поверх wear levelling предоставляет fsync/config и wear distribution,
  но `CONFIG_FATFS_IMMEDIATE_FSYNC` описан как улучшение consistency, не
  crash-atomic замена произвольного application файла:
  `docs/en/api-reference/storage/fatfs.rst:75–76`.
- Существенная граница WL: `components/wear_levelling/README.rst:15–27`.
  Default 512-byte performance mode может потерять целые 4096 bytes при power loss
  в erase; safety mode предварительно сохраняет данные для recovery. Safety
  mode WL не доказывает атомарность FAT metadata+rename+application update.
- SPIFFS не real-time, GC может занимать секунды, power loss способен повредить
  FS: `docs/en/api-reference/storage/spiffs.rst:15–20`. Для маленького recovery
  ledger это добавляет сложность и задержки без нужного преимущества.
- NVS документация сообщает 126-кратное отношение erase/write за счёт entries,
  но это не универсальная оценка срока службы конкретной платы. Blob размер,
  partition occupancy, GC, Flash endurance и temperature должны измеряться.
  Пример оценки порядка: один reserve каждые 15 min = 96 updates/day, 35 040/year;
  это число writes, НЕ erase cycles и НЕ гарантированный ресурс.
- Credentials записывать при provisioning/rotation, ledger только при действительно
  расходуемом permit или смене policy состояния; не на каждом callback/tick.
  Не flush журнал на каждом событии ради «надёжности»: это лишний wear.

## esp_restart и shutdown handlers

| Граница | Проверенный код | Что можно утверждать |
|---|---|---|
| Registration | `components/esp_system/esp_system.c:19–44` | Максимум 5 handlers, register/unregister возвращают ошибки; нет списка подтверждённых bounded handlers в API |
| Restart | `components/esp_system/esp_system.c:47–63` | Вызывает handlers в обратном порядке регистрации, синхронно. Затем suspend/preemption disable и restart_noos. Нет deadline/отмены handler |
| Wi-Fi handler | `components/esp_wifi/src/wifi_default.c:273–277` | Зарегистрирован cast esp_wifi_stop в shutdown_handler_t; return code shutdown callback не анализируется |
| Wi-Fi stop API | `components/esp_wifi/include/esp_wifi.h:445–456` | Возвращает esp_err_t; timeout argument/контракт WCET отсутствуют |
| No-OS watchdog | `components/esp_system/port/soc/esp32s3/system_internal.c:72–85` | RTC WDT активируется только после завершения всех shutdown handlers |
| Peripheral reset | тот же файл:34–65 | До reset peripherals выполняет UART tx wait; затем Wi-Fi/BT/прочие reset bits |

Следовательно, верхняя граница времени **от вызова esp_restart до перезапуска
не доказана**. Если handler не возвращается, noos RTC WDT ещё не включён данным
путём. Произвольный внешний watchdog timeout лишь задаёт иной аварийный путь:
он не доказывает корректное завершение I/O, сохранность записи и graceful reboot.
Не следует обходить handlers через private restart_noos или unregister Wi-Fi
handler только ради прохождения deadline.

Контракт coordinator до reboot может доказать: admission отозван, новые запросы
не стартуют, каждый owner подтвердил завершение/cleanup, storage ACK получен,
ошибки/тайм-ауты запрещают graceful reboot intent. Но после этого public
esp_restart всё равно вызывает зарегистрированные SDK handlers. Для исполнения
intent нужен отдельный аудит всех handlers, bounds аппаратных/library операций
и HIL. До этого restart executor — BLOCKED; reset intent в host не исполняется.

## Фактически выполнено / не выполнено

PASS: read-only анализ локальных SDK source/docs, проверка точного SHA,
выявление commit semantics, ambiguous error, debug secret log и HMAC eFuse path.
Документ создан отдельным проходом агента от реализации P2; это не независимый
внешний security audit.

NOT RUN: NVS host recovery suite SDK, torn writes на реальной Flash, retention
RTC при reset/brownout, entropy/key provisioning, filesystem crash tests,
конкретный esp_restart latency/WDT/USB/HIL. Устройство, SDK installation и
production/diagnostic code не изменялись этим проходом.
