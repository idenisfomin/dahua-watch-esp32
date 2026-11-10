# T-202 — Dahua RPC2 Default challenge-response: лабораторный контракт

Дата: 2026-10-29.
Статус: **user-reported RPC2 и офлайн MD5 helper; на ESP32-S3 RPC
авторизация, сеть и работа с Dahua НЕ реализованы**.

## Происхождение

Владелец сообщил успешную последовательность для своей Dahua:
1. `POST /RPC2_Login`, `global.login`, username и пустой password.
   Получены `realm`, `random`, `session`. Первый ответ `result=false`
   может означать ожидаемый challenge, а не реальный отказ входа.
2. При типе `Default`:
   `H1=UPPER_HEX(MD5(username+":"+realm+":"+password))`;
   `H2=UPPER_HEX(MD5(username+":"+random+":"+H1))`.
3. Повторный `global.login` с H2 в поле `password` и session
   из challenge. По сообщению владельца регистратор подтвердил вход.
4. На `POST /RPC2` использовали `userManager.getUserInfoAll`
   (учётные записи) и `userManager.getActiveUserInfoAll` (активные
   сеансы). Затем завершали свой сеанс через `global.logout`.

**Статус доказательств:** это сообщение владельца, не независимо
снятый и обезличенный лог RPC2. Реальные ответы, модель/firmware
в момент конкретного теста и полнота списка не зафиксированы.
Текущий стенд — DHI-XVR5104C-S2 в общей сети на HTTP,
планируемая целевая модель — DHI-NVR2216-I. Результаты XVR
нельзя автоматически переносить на NVR.

Формула сопоставлена с существующей реализацией C3:
`DahuaGuardC3/DahuaGuardC3.ino`, где в challenge дополнительно
проверяется error.code 268632079 и encryption Default.
Совместимость этих дополнительных полей нужно подтвердить
на текущем firmware, а не считать универсальной.

Вспомогательные независимые описания API, не официальная
спецификация конкретной Dahua:
- https://github.com/H3xano/dahua-rpc-api/blob/main/modules/01-authentication.md
- https://www.deniskucevic.com/blog/reverse-engineering-the-dahua-dvr-api

## Проектируемая state machine (пока не реализована)

`IDLE → CHALLENGE_REQUEST → CHALLENGE_VALIDATED →
PROOF_READY → AUTH_PENDING → AUTHENTICATED → LOGOUT_PENDING → IDLE`.

- Контроль RPC ID и структуры ответа, размеров realm/random/session,
  режима Default и типа каждого поля; не принимать произвольный
  `result=false` как challenge без ожидаемой структуры.
- После второго login проверять `result=true` и актуальную session,
  не полагаться на то, что session не меняется между фазами.
- Авторизованные вызовы — только read-only. Список пользователей
  и список активных сеансов имеют разные контракты JSON.
- `global.logout` должен выполняться в normal/cleanup пути.
  Даже при ошибке/таймауте локальная session должна очищаться.
- При Wi-Fi loss, HTTP ошибке, несовпадении RPC ID, malformed JSON
  или неожиданном challenge переходить в bounded `RETRY_WAIT`.
  Неполный снимок **не заменяет** доверенный baseline.
- Auto-delete на ESP32-S3 **отключён** и не является частью этого этапа.

## Реально добавленное ПО

`firmware/esp32s3/main/dahua_default_auth.c/.h` —
изолированный MD5 helper. Применяет Mbed TLS API для ESP-IDF 5.5.6,
содержит ограничения длины; очищает временные буферы H1, MD5 и
буфер с копией пароля после вычисления. Вычисленную H2 обязан
очистить вызывающий компонент после использования.

Никаких HTTP-запросов, реальных паролей, session, хранения во Flash
или запуска из `app_main` в этом модуле нет.
Host-тест применяет macOS CommonCrypto исключительно для проверки.
**Фактические офлайн-проверки:** `run_default_auth.sh` PASS
(независимый MD5-вектор и 7 дополнительных проверок); `clang --analyze`
для helper — 0 diagnostics; `idf.py reconfigure`, `idf.py build`,
`idf.py size` на ESP-IDF v5.5.6 — PASS. Объект
`dahua_default_auth.c.obj` фактически скомпилирован. Проверены
символ `mbedtls_md5` в `libmbedcrypto.a` и его наличие как
зависимости MD5-helper. Приложение по-прежнему не вызывает helper,
поэтому это **не HIL или сквозной логин**.
Регрессия `run_snapshot.sh`, `run_wifi_retry.sh`,
`run.sh` (T104-C), `run_t104d.sh` — PASS.
Образ приложения без нового вызываемого кода — 204720 байт
(single-app, около 80% раздела свободно).

Тестовый фиктивный вектор рассчитан независимо Python hashlib:
- login: `lab_account`; realm: `Test Realm 001`;
- random: `123456789`; password: `fixture-only-password`;
- H1: `8C1B3A19E1E78BA87F48129350480418`;
- H2: `83A1640489FCAF5F9A9AF91B75CF4ED8`.

Команда теста: `firmware/esp32s3/tests/host/run_default_auth.sh`.

## Безопасность и ограничения

**MD5 Default по HTTP не даёт конфиденциальности, подлинности
сервера или целостности сообщений.** Сетевой наблюдатель видит
challenge и hash response, что создаёт риск подбора пароля офлайн.
Сетевой атакующий может подменять ответы, вмешиваться в сессию.

До реальной авторизации нужно согласовать VLAN/ACL или иной
контролируемый изолированный сегмент, отсутствие интернет-проброса,
read-only отдельную учётную запись, минимальные права и корректную
проверку TLS при поддержке HTTPS. Если HTTPS недоступен — явно
документировать и принять остаточный риск HTTP.
В журналах/Telegram/Git запрещено публиковать пароли, session,
challenge, H1/H2, IP и идентификаторы устройства.

На ESP32-S3 пока нет сетевого входа, provisioning, session management,
Dahua HTTP transport и HIL с реальным XVR. Официальный источник API
MD5 в ESP-IDF:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/mbedtls.html
