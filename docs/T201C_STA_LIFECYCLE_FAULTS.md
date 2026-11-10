# T-201-C — независимая проверка жизненного цикла STA

Дата: 2026-10-30. Ветка: lab/t201c-sta-lifecycle-offline.
Основание: commit 9956566. Испытания — только на host с ESP-IDF mocks.

## Мотивация и источники

Исследован код STA в firmware/esp32s3/main/wifi_sta_service.c,
документация и локальные исходники ESP-IDF v5.5.6
(SDK git 880a203ae603d08a94d06aa01e0d6761958e5e9e),
включая esp_wifi_start/stop и esp_netif_dhcpc_stop_api.
При отказе start неизвестно, какие ресурсы успел создать драйвер.
Повторный stop после частичного отказа не следует объявлять безопасным
без проверки возвращаемых ошибок и SDK-internal state.

Отдельный тестовый runner:
firmware/esp32s3/tests/host/run_t201c.sh
Для sanitizer: T201C_SANITIZERS=1 firmware/esp32s3/tests/host/run_t201c.sh
Каждый сценарий исполняется в отдельном процессе, чтобы FAULTED
предыдущего сценария не искажал результаты другого.

## Сценарии и установленные результаты

| Fault injection | Контракт | Результат на host mock |
| --- | --- | --- |
| start отказал; stop имитирует NOT_STARTED | Сохранить ресурсы в FAULTED, никакого повторного cleanup | PASS |
| start отказал; stop успешен | Освободить ресурсы, возвратить исходную ошибку start | PASS |
| DHCP stop = ALREADY_STOPPED | Штатно освободить netif/driver/queue | PASS |
| DHCP stop = IF_NOT_READY | FAULTED; сохранить ещё существующие ресурсы без повторного free | PASS |
| WIFI/IP события приходят внутри stop | Отбросить по закрытому atomic event gate, сессию закрыть один раз | PASS |
| Старая GOT_IP имеет чужой указатель netif | Не принимать IP, не переходить ONLINE | PASS |
| Старая GOT_IP имеет тот же повторно выданный адрес netif | Безопасно отличить старый IP от нового | **НЕ ВЫПОЛНЕНО: ABA-риск воспроизведён** |

ESP_ERR_WIFI_NOT_STARTED для esp_wifi_stop здесь — специально
инжектированная гипотеза отказа, а НЕ подтверждённый статус,
который драйвер вернёт при частичном start. Официальный header
esp_wifi.h перечисляет для stop ESP_OK и ESP_ERR_WIFI_NOT_INIT.
Данное испытание подтверждает только fail-closed обработку
неизвестной ошибки.

## Открытый дефект: одинаковые адреса netif после stop/start

В callback IP_EVENT_STA_GOT_IP проверяется только совпадение
got->esp_netif с service.netif. Аллокатор может выдать после
пересоздания адрес прежнего объекта. Тест, имитирующий
старое GOT_IP с таким же указателем в новой фазе CONNECTING,
воспроизводит ложный ONLINE.

Это **не подтверждённый hardware exploit**, а воспроизводимая
недостаточность проверки корреляции в нашем тестовом коде.
Неизвестно, допускает ли реальный ESP-IDF обработку такого
запоздалого события новым зарегистрированным callback.
Считать текущую проверку указателя доказательством безопасности
после быстрого restart нельзя. Этот баг НЕ исправлялся в T201-C.

## Необходимые этапы перед production activation

1. По коду esp_event установить гарантию quiescence после
   instance_unregister, статус уже поставленных в очередь
   IP_EVENT_STA_GOT_IP и порядок доставки после restart.
2. Спроектировать и испытать generation-aware обработку
   или полноценный барьер stop/start, не опирающийся
   исключительно на повторно используемый pointer.
   Не придумывать токен на API, которое его не предоставляет.
3. Аппаратно проверить race RX/stop, DHCP, задержанные события,
   многократный restart, heap, stack, watchdog и radio-off.
4. До снятия blocker не вызывать STA из app_main, не активировать
   сетевые действия Dahua и Telegram.

## Изменения и ограничения

Изменены только host mocks, тестовый runner, тесты и документация.
Production STA source, C3, app_main, ESP-IDF, NVS/Flash/eFuse
и параметры безопасности не изменялись.
Сеть, реальная ESP32, Tailscale и Dahua не использовались.
Host ASan/UBSan не моделирует internal ESP-IDF/lwIP tasks.

## Реально выполненные проверки 2026-10-30

- T201C_SANITIZERS=1 tests/host/run_t201c.sh:
  шесть корректных политик отказов подтверждены;
  седьмой тест отдельно печатает KNOWN_RISK_REPRODUCED
  и фиксирует опасное поведение, **не** является PASS безопасности.
- WIFI_STA_SANITIZERS=1 tests/host/run_wifi_sta_service.sh,
  WIFI_SM_SANITIZERS=1 tests/host/run_wifi_link_state.sh,
  run_wifi_retry.sh, run_snapshot.sh, run_default_auth.sh,
  RPC2_TEST_SANITIZERS=1 run_rpc2.sh,
  run_https_adapter.sh, run.sh, run_t104d.sh:
  завершились PASS; T104D включает намеренные FAIL тесты
  негативных сценариев, итоговый host runner PASS.
- Clang --analyze для wifi_sta_service.c
  с host stubs: **0 диагностик**.
- ESP-IDF v5.5.6 reconfigure/build/size выполнялись;
  образ 204720 bytes (файл), app partition около 80% свободно.
  Производственный Wi-Fi service не изменён и не активен
  из app_main. Это не тест ESP32-S3 на реальном железе.
- git diff --check PASS, никаких физических и сетевых
  операций, никаких коммитов в SDK/C3, без push/flash/eFuse.

Остаточный риск: ABA/stale GOT_IP.
Итог T201-C — **частично пройденный офлайн-этап
с открытым safety blocker**, а не завершённая реализация STA.
