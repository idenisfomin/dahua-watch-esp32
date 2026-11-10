# ESP32-S3 Wi-Fi diagnostic — T201-G

Самостоятельный ESP-IDF v5.5.6 проект. Только офлайн-подготовка; не прошивать
плату рядом с Dahua без нового аппаратного разрешения и плана восстановления.
Никакой production source не подключается. PSRAM не требуется.

Сборка без USB:

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd /Users/getapp/Projects/dahua-watch-esp32/firmware/esp32s3-diagnostic
idf.py reconfigure build size
sh tests/run.sh
```

Будущий операторский интерфейс — UART stdin, строки LF, без echo приложения.
На терминале отключить local echo и запись ввода. Только вымышленные credentials
отдельной изолированной AP. Никаких рабочих SSID/паролей.

- При boot MODE A: callbacks зарегистрированы, Wi-Fi driver не запущен.
- `ARM TEST`: явно разрешить последующие диагностические команды.
- `JOIN <test-ssid> <test-password>`: один RAM-only init/start, без connect.
  Только ASCII без пробелов, SSID до 32, пароль 8–63 байта. Не сохранять строку.
- `CONNECT`: явно вызвать одну попытку (MODE B), номер — controller attempt.
- `DISCONNECT`: явно оборвать связь. Автоповтора нет.
- `MARK`: MODE C, post marker/наблюдение ACK; это НЕ сертификат quiescence.
- `DHCP_STOP`: экспериментально остановить DHCP; после него для чистого нового
  сценария нужен перезапуск diagnostic target по отдельному плану. Команды
  восстановления DHCP в этой версии нет.
- `STOP`: остановить driver один раз. Restart и teardown не реализованы:
  объекты/callback targets удерживаются до reboot. Повтор STOP не освобождает их.

Transport всегда CLOSED. Никаких RPC2, Telegram, HTTP server, OTA или auto-delete.
MODE D реализован на host; аппаратной автоматической fault injection нет.
SDK logging отключается после входа app_main; boot logs могут содержать служебные
данные устройства, поэтому сырые HIL логи не публиковать без проверки.
[Отчёт](../../docs/T201G_S3_WIFI_DIAGNOSTIC.md).

## T201-G1: общий controller и fault injection

app_main теперь только вызывает controller_boot/pump. Host runner компилирует
тот же controller.c с SDK stubs, а не копию автомата:

```sh
sh tests/controller_host/run.sh
CONTROLLER_TSAN=1 sh tests/controller_host/run.sh
T201G_TSAN=1 sh tests/run.sh
```

Общий tests/run.sh включает observer, gate и controller. 34 изолированных
controller сценария: ошибки boot/SDK, очереди, UART framing/parser, тайм-ауты,
late events, saturation и конкурентные producers. SDK-helper с assert заменён
new/attach/default handlers; ресурсы сохраняются до reboot при отказе.
CONNECT во время текущей попытки/ожидания DISCONNECTED отвергается.
Тайм-ауты считаются от нулевой отметки и проверяются до очереди событий;
после FAULTED ARM и прочие команды не возобновляют SDK операции.
Строка длиннее лимита отбрасывается до newline, даже при частичных UART reads.
Временные buffers очищаются, но SDK/libc/queue копии в RAM полностью не гарантированы.
PHY persistence по-прежнему off, gate CLOSED, hardware security state UNKNOWN.
[Отчёт G1](../../docs/T201G1_CONTROLLER_FAULT_INJECTION.md).

## T201-G1.1: поздние события после STOP/DISCONNECT

Controller runner теперь содержит 49 сценариев (34 прежних +15 новых).
STOP/DISCONNECT сразу очищают link/IP; поздний CONNECTED не восстанавливает
flags вне разрешённой фазы. Событие остаётся в журнале: original base/id/event,
sequence, callback time и `phase_allowed=0`. `phase_allowed=1` — только допуск
по текущей фазе, не source correlation, физическое подтверждение или доступность
сети. При FAULTED состояние не восстанавливается; повторного JOIN/start после
STOP нет. Gate всегда CLOSED. Первое разрешённое подключение и его дубликаты
проверены; ACK не доказывает quiescence. Команды сборки/тестов выше неизменны.
[Отчёт G1.1](../../docs/T201G11_LATE_WIFI_EVENTS.md),
[security review](../../docs/T201G11_SECURITY_REVIEW.md).
