# T201-G1 — отдельный security/code review

2026-10-31. Выполнен отдельным проходом тем же Codex; не внешний аудит.
Рассмотрены реальный controller diff, SDK boundaries, tests и compile isolation.

## Исправленные замечания

- P1: partial UART EOF после overlong input позволял потерять границу команды.
  Общий input_byte сохраняет discard до newline; S41 не исполняет suffix STOP.
- P1: default create helper мог abort; заменён new/attach/default handlers с
  проверками. Не выдаём это за удаление всех SDK-internal assert путей.
- P1: таймер timestamp=0 был неактивен; явные pending flags и deadline-first
  обработка теперь не позволяют queued ACK/GOT отменить истёкший timeout.
- P2: lost increments в dropped load/store; lock-free saturating CAS проверен
  четырьмя pthreads, UINT32_MAX и TSan. Не заявляется wait-free latency.
- P2: повторные CONNECT и post-STOP команды; guards и host sequence tests.
- P2: late GOT после intentional disconnect/stop мог повторно validated;
  теперь подавляется по controller phase, но source correlation всё ещё UNKNOWN.
- P2: command queue overflow только печатался; теперь sticky fault до исполнения
  накопленных команд. Error buffer/фиксированные API names дают безопасную диагностику.

## Оставшиеся ограничения

- P1/HIL: start/stop failure может оставить радио активным. FAULTED блокирует новые
  команды, но не доказывает radio-off. Испытывать только isolated AP/отдельную плату.
- P1/SDK: скрытые post errors, internal rollback, default handlers и RX quiescence
  не покрыты public return-code mocks. Требуется instrumentation отдельной SDK копии.
- P2/lifetime: controller не вызывает destroy/deinit/unregister; ресурсы удерживаются
  один lifecycle до reboot. Нет double-free пути, но SDK heap-leak freedom не доказана.
- P2/concurrency: host queues используют mutex как RTOS boundary. TSan проверяет
  наши callback/submit/worker и counter, не FreeRTOS SMP или закрытый Wi-Fi driver.
  Потеря события во время уже выполняющегося SDK вызова не отменяет этот вызов;
  checked/pump запрещают дальнейшие стадии. Transport постоянно CLOSED.
- P2/secrets: queue/libc/SDK RAM copies не гарантированно очищены. Тест доказывает
  wipe caller buffers и live cfg перед start, отсутствие fixture strings в output;
  не доказывает абсолютное удаление всех секретов. Только synthetic credentials.
- P2/diagnostics: real source epoch отсутствует; validated — snapshot, не ONLINE
  и не гарантия доступности сети. Error buffer не видит все SDK failures.
- P2/HIL: hardware security state, heap peak/stack high-watermark и точный UART
  режим UNKNOWN. Runtime WDT не выключался, но стендовая проверка необходима.

P0 в рассмотренном offline scope не обнаружено. Offline-контроллер проверен
для политики retention/fail-closed; аппаратная приёмка и production reconnect
не даны. Все запреты production guards, app_main/C3/SDK/Flash сохранены.
