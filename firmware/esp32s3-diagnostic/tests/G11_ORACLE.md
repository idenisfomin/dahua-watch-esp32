# T201-G1.1: oracle до изменения controller

2026-10-31. Новые S50–S64 используют тот же controller.c. Каждый — отдельный
процесс, setup=boot+ARM+JOIN, без connect. B=число SDK/RTOS вызовов после setup;
queue send/receive и clock не входят в calls. Ожидания заданы до исправления.
F=(started,link,ip,validated,fault). Transport во всех случаях CLOSED.

| S | Последовательность | Конечные F | calls−B; connect/stop |
|---|---|---|---|
|50|STOP → CONNECTED|00000|1; 0/1|
|51|Активная сессия → STOP → GOT|00000|3; 1/1|
|52|Активная сессия → STOP → CONNECTED → GOT|00000|3; 1/1|
|53|Активная → DISCONNECT → CONNECTED|10000|3; 1/0|
|54|Активная → DISCONNECT → GOT|10000|3; 1/0|
|55|Активная → ошибка MARK → CONNECTED|10001|3; 1/0|
|56|Активная → ошибка MARK → GOT|10001|3; 1/0|
|57|Активная → ошибка MARK → ACK|10001|3; 1/0|
|58|CONNECT → CONNECTED дважды → GOT → CONNECTED|11110|2; 1/0|
|59|CONNECT → CONNECTED → GOT|11110|2; 1/0|
|60|CONNECT pending → STOP → CONNECTED → GOT|00000|2; 1/1|
|61|Активная → ошибка STOP → CONNECTED → GOT|10001|3; 1/1|
|62|Активная → STOP → два STOP event|00000|3; 1/1|
|63|Активная → STOP → LOST|00000|3; 1/1|
|64|Активная → STOP → CONNECT/JOIN/STOP commands|00000|3; 1/1|

Активная сессия=CONNECT → CONNECTED → GOT (snapshot stub успешен).
S53/54 дополнительно проверяют late CONNECTED/GOT после DISCONNECTED, до новой
команды CONNECT: flags остаются 10000, SDK вызовов нет. Затем явный CONNECT и
CONNECTED/GOT разрешены: F=11110, calls−B=5, connect=2. Это phase eligibility,
не source correlation. S55–57/61: повторные команды после fault без SDK вызовов.
S51–54 проверяют сброс link уже при STOP/DISCONNECT, не только после callback.
Каждое доставленное событие учитывается sequence; rejected GOT не вызывает
snapshot API. S50 печатает фактические F перед assert для исходного FAIL.
Не предполагаются реальные порядок, quiescence или достижимость событий SDK.
