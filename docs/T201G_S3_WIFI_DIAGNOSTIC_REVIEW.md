# T201-G — отдельный code/security review

2026-10-31. Самопроверка отдельным проходом; не внешний аудит.

Проверено: отдельные CMake/target/app_main; production graph без diagnostic sources;
нет RPC2/HTTP/Telegram/OTA calls. Driver не init/start до двух явных операторских
команд ARM TEST/JOIN; connect отдельно. WIFI_STORAGE_RAM до set_config,
nvs_enable=0, PHY calibration persistence выключено, NVS APIs не вызываются.
Ограниченные static queues, saturating dropped, sticky fault, отсутствие raw
payload/SSID/password logging. Поправлено очищение flags при sequence UINT32_MAX;
добавлена проверка границы с исходно true flags.

Transport: firmware gate всегда closed; host mutex обеспечивает общую точку
линеаризации admission/close/complete, reopen ждёт active=0. Ticket один на
операцию, не копируемый. pthread TSan/ASan/UBSan прошли; это не FreeRTOS proof.

Оставшиеся ограничения:
- P1/HIL: команды запускают реальное радио после ARM/JOIN. Изолированная AP и
  отдельное аппаратное разрешение обязательны; программно принадлежность SSID
  к тестовой сети не доказывается. Текущая задача не выполняла аппаратных действий.
- P1/coverage: controller main.c не покрыт отдельными host SDK stubs; negative
  API/queue/timeout сценарии частично покрываются прежними тестами другого STA,
  что не доказывает этот controller. Runtime-HIL и полный controller harness открыты.
- P1/transport: host mutex не включён в firmware. Cancel/inflight на FreeRTOS
  не реализованы; настоящие транспортные операции недоступны.
- P2/lifetime: default create helper может assert; после ошибки ресурсы удерживаются
  до reboot. Нет destroy/unregister/повторного start, значит нет обещания cleanup.
- P2/logging: SDK producer/time неизвестны, attempt_at_delivery может не совпасть
  с источником; snapshot IP не доказывает актуальность события.
- P2/resources: события bounded, но printf может отставать и приводить к overflow;
  fault диагностируется. Heap/stack/WDT ещё не измерены на плате.
- P2/secrets: queue storage может удерживать volatile копию команды, поэтому
  допускаются только synthetic credentials. Terminal local echo должен быть off.
- P2/recovery: после DHCP_STOP новый сценарий требует контролируемого reboot;
  отсутствие ACK не разблокирует ничего, ACK timeout 5 s подготовлен, controller host injection не выполнен.

Достаточно для compile-only диагностического каркаса и подготовки HIL-плана;
полная host-приёмка всех 20 сценариев контроллера не заявляется.
