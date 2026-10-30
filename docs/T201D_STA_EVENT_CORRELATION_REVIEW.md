# T-201-D — отдельный code/security review

Дата: 2026-10-30. Проверка выполнена отдельным проходом тем же Codex,
не независимым внешним аудитором и не аппаратным испытанием.
Область: diff от 2c1c855, STA source/header, host tests/runners,
link state machine и изученные контракты SDK v5.5.6.
Метод: codex-dev-workflows:code-review, сверка с заранее записанными
критериями T201D_STA_EVENT_CORRELATION.md.

## Блокеры выпуска

- **P1 / доступность:** wifi_sta_service.c, guard `connect_used`:
  после первого обрыва/timeout/error повторный connect запрещён. Это
  преднамеренный вариант C, но FR-01 не выполнено. До production требуется
  доказанный барьер/source correlation, затем reconnect HIL. Нельзя выдавать
  эту ветку за работоспособное автоматическое восстановление.
- **P1 / границы доказательства:** wifi_sta_service.h, ownership from boot:
  если другой код уже использовал STA или повторно подключает драйвер,
  наши latches не описывают реальную историю источника. Интеграция должна
  обеспечить единственного владельца с начала boot, отключённый roaming и
  отсутствие внешних WIFI/IP producers. app_main пока не активирует сервис.
- **P1 / SDK и HIL:** успешные host проверки не доказывают радио/RX quiescence,
  внутренний rollback, timer cleanup или достижимость исходного ABA. Эти
  вопросы остаются блокирующими для снятия C; подробные SDK references в отчёте.

## Проверенные свойства локального изменения

- Latches устанавливаются до attach/connect и не сбрасываются через stop,
  init link state, ошибку SDK или повторный start. Callback их не меняет;
  только owner task читает/пишет их. Новых shared-data races не добавлено.
- Retry poll может временно выставить CONNECTING, но guard немедленно
  вызывает fault/stop, прежде чем owner снова читает события/вызывает IP_READY.
- Stop закрывает atomic gate до SDK cleanup, targets сохраняются до
  успешного unregister всех callbacks. При cleanup failure память удерживается,
  повторный stop возвращает sticky error. Очередь и netif не освобождаются дважды.
- Overflow, LOST_IP и DISCONNECTED сохраняют fail-closed/закрытие сессий.
  Дубликаты не создают повторный IP_READY/CLOSE_SOCKETS. FIRST ONLINE проверен.
- WIFI_STORAGE_RAM, nvs_enable=0, WPA2/PMF, wipe config и bounded queue=16
  не менялись. Секретов/логирования payload/новых Flash writes нет.
- app_main, C3, SDK, retry/state-machine source и конфигурация сборки
  не менялись. Новых зависимостей, задержек, задач или таймеров нет.
- Проверки init-failure сохранены для всех стадий и вынесены в процессы;
  тестовый код не сбрасывает защитные production latches. Обновлённый oracle
  явно проверяет отказ restart, а не успешное восстановление.
- Известный предел: mock netif статический, реальное освобождение netif SDK
  не покрыто ASan. Очередь malloc/free покрыта; retained callbacks и счётчики
  подтверждают отсутствие повторных операций в проверенных host-путях.

Дополнительных дефектов, нарушающих ограниченный контракт C, в этом проходе
не обнаружено. Временная блокировка допустима как лабораторный результат;
production/reconnect approval не дано.
