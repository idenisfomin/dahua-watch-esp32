# T-201 — Wi-Fi STA state machine ESP32-S3, офлайн-этап

Дата: 2026-10-30.
Ветка: `lab/t201-wifi-offline-state`.
Исходная ветка: `lab/t202-rpc2-readonly-offline`, коммит `b60bd67`.

Статус: **реализована и протестирована офлайн-логика состояний
подключения, НЕ подключена к esp_wifi, Wi-Fi-радио и железо
не проверялись**.

## Реализованный контракт

`firmware/esp32s3/main/wifi_link_state.c/.h` — детерминированный
C11 автомат без динамической памяти, сетевых библиотек,
учётных данных, доступа к Flash/NVS или GPIO.
Повторно использует проверенный `wifi_retry_delay_ms`.

Состояния:

- `DISABLED`: все события игнорируются до явного старта.
- `WAITING`: до установленного monotonic deadline новые попытки
  не выдаются. После наступления deadline ровно одна команда
  `WIFI_LINK_CONNECT` (будущий драйвер вызывает esp_wifi_connect).
- `CONNECTING`: IP ещё нет, сетевые RPC2/Telegram действия запрещены.
  Если за 30 секунд не получен IPv4: выдать
  `WIFI_LINK_DISCONNECT`, перейти в backoff.
- `ONLINE`: только после явного события получения IPv4
  (`IP_EVENT_STA_GOT_IP`). Повторные события игнорируются,
  смена IPv4 возвращает `WIFI_LINK_IP_CHANGED` (пересоздать сокеты).

При потере Wi-Fi из ONLINE `WIFI_LINK_CLOSE_SOCKETS` требует
немедленно закрыть все сетевые сессии; при потере IPv4 без
Wi-Fi disconnect `WIFI_LINK_RESET_LINK` означает закрыть сокеты
и вызвать esp_wifi_disconnect. Повторные события disconnect,
поздний GOT_IP после перехода в WAITING и события после stop
не запускают повторные попытки.

Backoff: **1, 2, 4, 8 секунд, затем 300 секунд**, счётчик
неудач насыщается на 5. Первый IP_READY сбрасывает счётчик.
Нет внутренних sleep/retry циклов; последовательность
попыток управляется будущим worker. Все deadlines —
монотонные миллисекунды (в IDF использовать
`esp_timer_get_time()/1000`). Сложение времени защищено
от переполнения uint64, время, идущее назад, не продвигает
планирование. После reboot состояние инициализируется с нуля.

## Ограничения текущего этапа

- **ESP-IDF Wi-Fi STA driver, esp_event callbacks, DHCP,
  DNS, SNTP, синхронизация системного времени, TLS
  и безопасный provisioning ещё не реализованы.**
- Функции не вызываются из `app_main` (там только
  ранее проверенная T104-C/D1 диагностика). Реальные
  радиопередачи, TCP, HTTP и Dahua отсутствуют.
- Нет доступа к домашней или рабочей Wi-Fi сети, нет
  SSID/паролей в коде, NVS/Git/логах.
- В будущем event handler должен передавать события
  **сериализованному worker**; не следует выполнять
  TLS, RPC2 или блокирующие действия из event callback.
  `WIFI_LINK_CLOSE_SOCKETS`, `RESET_LINK` и `IP_CHANGED`
  обязаны инвалидировать действующие Dahua/Telegram сессии.
- Пока нет идентификатора попытки для асинхронных
  событий самого ESP-IDF; отложенный GOT_IP во время
  новой CONNECTING-попытки требует отдельной проверки
  в интеграционных тестах с драйвером.
- Для многих устройств одновременный fixed backoff
  без jitter может создавать синхронные пики
  нагрузки. Jitter нужно добавить на уровне worker
  с bounded randomness после согласования SLA.
- Наличие WLAN IPv4 не доказывает доступность
  DNS, интернета, Telegram или регистратора.

## Критерии приёмки офлайн-этапа

1. Состояния и переходы проходят host C11 тесты:
   старт/IP/change/stop; дубликаты; шесть уровней
   backoff; сброс после восстановления; 30-секундный
   timeout; поздние события; синхронная ошибка
   connect; потеря IP до отключения Wi-Fi;
   monotonic clock, переполнение uint64 и NULL.
   Дополнительно 20000 детерминированных событий с проверкой
   инвариантов состояний и возвращённых действий.
2. `WIFI_SM_SANITIZERS=1` для host-тестов — ASan/UBSan PASS.
3. Независимый Clang static analyzer — без диагностик.
4. Предыдущие host-тесты T104-C/D1, Dahua RPC2,
   HTTPS и MD5 — регрессия PASS.
5. `idf.py reconfigure/build/size` в установленном
   ESP-IDF v5.5.6 — PASS. Исходник должен быть
   включён в CMake, даже если код не вызван из app_main.
6. Нет новых секретов, изменений Dahua, GPIO,
   eFuse/Flash, сетевых запросов и физической
   прошивки. Git commit только в лабораторной ветке.

## Следующий этап — без необоснованных гарантий

1. Реализовать тонкую ESP-IDF обвязку с `esp_wifi_set_storage(
   WIFI_STORAGE_RAM)`, STA событиями и сетевым worker, но
   не активировать её из `app_main` до определения
   защищённого provisioning.
2. Для каждого события выставить в worker одну команду,
   измерить стек/free internal heap и проверить отказ
   `esp_wifi_connect`, отсутствие DHCP и перезагрузку.
3. Спроектировать персональную защищённую настройку и
   отзыв Wi-Fi/Dahua/Telegram секретов; не переносить
   обычную NVS ESP32-C3.
4. Только после отдельного разрешения — аппаратный HIL
   и T104-D2 с реальными Wi-Fi/TLS нагрузками.
5. T-202 real login остаётся BLOCKED до защищённого
   транспорта, подтверждённого firmware и прав.

Официальные ссылки:
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-guides/wifi.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/network/esp_wifi.html

## Фактические результаты проверок (2026-10-30)

- `WIFI_SM_SANITIZERS=1 tests/host/run_wifi_link_state.sh`:
  **PASS**, включая 20000 воспроизводимых событий с проверкой
  инвариантов и шесть отдельных категорий тестов.
  Использованы AddressSanitizer и UndefinedBehaviorSanitizer.
- `tests/host/run_wifi_retry.sh`: PASS.
- Регрессионные `run_default_auth.sh`, `run_snapshot.sh`,
  `run_rpc2.sh`, `run_https_adapter.sh`, `run.sh` (T104-C)
  и `run_t104d.sh` (T104-D1): PASS.
- `clang --analyze` для нового `wifi_link_state.c`:
  **0 диагностик**.
- Реальная сборка ESP-IDF **v5.5.6**:
  `idf.py reconfigure`, `idf.py build`, `idf.py size` —
  **PASS**, бинарник лабораторного приложения 204720 байт,
  свободно около 80% single-app partition. Новый код
  скомпилирован, но **не подключён к app_main** и может быть
  исключён линкером.
- Никаких физических, сетевых, Tailscale/Dahua,
  аппаратных или provisioning тестов не было.

Ограничения проверок: sanitizer/host tests доказывают
только проверенные программные сценарии. Компиляция
не является доказательством работы Wi-Fi на ESP32-S3.
Т-201 остаётся IN_PROGRESS.
