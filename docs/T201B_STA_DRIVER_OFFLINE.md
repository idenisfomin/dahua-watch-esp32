# T-201-B — ESP-IDF Wi-Fi STA adapter, офлайн-подэтап

Дата: 2026-10-30. Ветка: lab/t201-wifi-offline-state.
Статус: **исходники и mock-тесты, без запусков на ESP32-S3**.

Дополнение 2026-10-30: прямой аварийный create helper заменён проверяемыми
API, очистка при отказе останавливается с карантином ресурсов. Полный аудит,
матрица ошибок и оставшиеся блокеры SDK:
[T201B_STA_INIT_RECOVERY.md](T201B_STA_INIT_RECOVERY.md).

## Реализовано

Компоненты firmware/esp32s3/main/wifi_sta_service.c/.h:
- Вход через wifi_sta_service_start_ram_only(SSID, PSK, PMF,
  callback, ctx). Вызов разрешён только будущему
  сериализованному worker после доверенного provisioning.
  Драйвер предварительно проверяет строки: SSID 1–32,
  PSK 8–63 байт (WPA2/3 Personal), callback обязателен.
- Существующие esp_netif_init() и default ESP event loop
  должны быть созданы вызывающим приложением **заранее**.
  Обвязка создаёт STA netif, инициализирует esp_wifi,
  ставит WIFI_STORAGE_RAM **до** установки cfg,
  выбирает WIFI_MODE_STA, WPA2_PSK как минимальную
  authmode и PMF capable (PMF required по опции).
  Поля cfg в стеке обнуляются до выхода.
- Регистрирует WIFI_EVENT STA_START/STOP/DISCONNECTED и
  IP_EVENT_STA_GOT_IP/LOST_IP. Обработчик только кладёт
  короткое событие в FreeRTOS queue длиной 16
  (xQueueSend(...,0)); не вызывает esp_wifi_connect,
  TLS, Dahua или Telegram.
- wifi_sta_service_pump() — один владеющий task, не
  ESP-IDF event callback. Он обрабатывает не больше 16
  событий за вызов, обновляет прежний wifi_link_state,
  выполняет строго предусмотренный connect/disconnect.
- callback указывает владельцу, когда надо закрыть
  Dahua/Telegram сокеты, инвалидировать сессии
  и переподключиться только после нового GOT_IP.
  callback должен только планировать действия и
  не делать блокирующие RPC вызовы синхронно.
- Queue overflow или неожиданный STA_STOP вызывает
  **fail-stop**: прекращение Wi-Fi, очистка обработчиков,
  уничтожение очереди при успешной очистке, faulted=true до reboot.
  При ошибке cleanup оставшиеся ресурсы удерживаются в карантине;
  повторные cleanup/start запрещены, код доступен через cleanup_error API.
- На clean stop освобождается STA/netif/driver/queue.
  В приложении нет incoming SoftAP/web сервера,
  конфигурация не пишется в Flash.

## Проверенные контракты ESP-IDF v5.5.6

- WIFI_STORAGE_RAM хранит настройки драйвера в оперативной
  памяти, а WIFI_STORAGE_FLASH — значение по умолчанию.
- IP_EVENT_STA_GOT_IP требуется для начала socket работы;
  IP_CHANGE и disconnect требуют закрытия сокетов.
- esp_netif_create_default_wifi_sta() может ASSERT/ABORT; в текущем сервисе
  он больше не используется. Внутренний start_api и скрытые ошибки rollback
  SDK остаются блокерами полной отказоустойчивости (см. дополнение выше).

## Неизвестное и риски

- Нет подтверждения работы драйвера на реальном чипе:
  Wi-Fi радио, watchdog, DHCP, сеть, стек, heap и
  энергопотребление не измерены.
- Начало и завершение driver могут иметь асинхронные
  события и гонки, которые не гарантированно
  воспроизводит mock. Возможен запоздалый GOT_IP
  новой попытки: нужны аппаратные adversarial тесты.
- Нет active SNTP, диагностики DNS/интернета,
  сети Dahua и Tailscale. Состояние link ONLINE
  подтверждает только IPv4, не Internet/TLS.
- Нет ограниченной политикой jitter на уровнях retry.
- RAM-only не гарантирует недоступность credential при
  физической атаке; не очищает ранее сохранённую NVS
  автоматически; внутренние логи ESP-IDF надо проверить.
- Реальные secrets не передавались. Невозможно запускать
  компонент в app_main, пока нет утверждённого
  security provisioning (см. T301 gate).

## Тесты

tests/host/run_wifi_sta_service.sh: mock ESP-IDF и FreeRTOS
с проверками неверных credentials, обязательного callback,
WIFI_STORAGE_RAM до set_config, PMF/WPA2, cleanup
при ошибках init/storage/config/start и регистрации
обработчиков, connect/GOT_IP/IP_CHANGED/LOST_IP,
кратковременного обрыва, timer-based retry,
30s DHCP timeout, чужого netif, переполнения очереди
с запрещённым повторным запуском.

WIFI_STA_SANITIZERS=1 — дополнительный ASan/UBSan.
Этот тест использует MOCK, не доказательство
полноценного SDK или аппаратной работы.

Текущий app_main неизменён: никаких Wi-Fi вызовов
при загрузке устройства нет. Прошивать не требуется
и без отдельного разрешения нельзя.


## Фактические проверки перед фиксацией изменений

2026-10-30, установленный ESP-IDF **v5.5.6**, target esp32s3:

- WIFI_STA_SANITIZERS=1 tests/host/run_wifi_sta_service.sh —
  **PASS**. Проверены неверные/короткие credentials,
  обязательный notification callback, порядок RAM storage
  до установки cfg, минимальная WPA2 policy и PMF,
  ошибка init/storage/config/start/register (каждая из
  трёх регистраций), неверный netif, CONNECT/DHCP timeout,
  GOT_IP/IP_CHANGED/LOST_IP, нормальное освобождение
  ресурсов и fail-stop при переполнении очереди.
- WIFI_SM_SANITIZERS=1 tests/host/run_wifi_link_state.sh —
  **PASS**, включая ранее проверенные 20000 событий.
- Регрессия host: Wi-Fi retry, Dahua snapshot, MD5,
  RPC2 (с ASan/UBSan), HTTPS adapter,
  T104-C и T104-D1 — **PASS**.
- Clang static analyzer для STA adapter с host ABI
  stubs — **0 диагностик**.
- Реальный idf.py reconfigure/build/size — **PASS**.
  В ходе сборки создан wifi_sta_service.c.obj.
  Размер лабораторного образа 204720 байт, раздел
  single-app свободен примерно на 80%.
  Функции не вызываются из app_main, поэтому
  неиспользуемый код может исключаться линкером.
- Сеть и физическая ESP32 не использовались.
  **Этот набор результатов не доказывает ни работу
  на настоящей ESP32, ни защищённость provisioning.**
