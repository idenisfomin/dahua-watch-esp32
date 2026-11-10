# T-202 — HTTPS-only Mac RPC2 read-only preflight: фактическая проверка

Дата: 2026-11-03.
**Статус:** HOST/OFFLINE PASS, live Dahua authentication **NOT RUN / BLOCKED**.
Ветка: `lab/t202-readonly-auth-preflight-20261103`, исходная чистая база `ef7e727`, doc-first спецификация `1e68ef1`.

## Что реально реализовано

- `tools/t202_readonly_probe.c`: отдельный **macOS-only** TLS транспорт
  через системный libcurl, который вызывает существующий
  `dahua_rpc2_read_users_once()`. Он не копирует алгоритм MD5/JSON и не
  подключается к ESP32 `app_main`.
- Один RFC1918 IPv4-адрес, полный hostname/сертификат и CA PEM file;
  `CURLOPT_RESOLVE` привязывает hostname:port к явно разрешённому IP.
  Сертификат и hostname должны пройти проверки libcurl;
  `CURLOPT_SSL_VERIFYPEER=1`, `CURLOPT_SSL_VERIFYHOST=2`,
  TLS минимум 1.2. HTTP/redirect/proxy/дополнительные
  RPC/автоматические retry отсутствуют.
- Строгий парсер канонического IPv4 предотвращает неоднозначные
  адреса с ведущими нулями. Только hostname ASCII DNS-label,
  точная граница порта 1..65535.
- `--dry-run`: только синтаксис, **не проверяет фактический CA, HTTPS,
  доступность регистратора или учётные данные**.
  `--allow-live` требует отдельного явного запуска в
  **интерактивном локальном TTY**, затем проверяет CA PEM.
- Имя пользователя/пароль считываются только через `readpassphrase`
  в локальном TTY, не передаются в аргументах, env или Git,
  пароль без эха, буферы очищаются после сессии.
  Обнаруживаемая длина у границы буфера запрещает обращение
  к регистратору во избежание усечения.
- В stdout только типизированный результат и количество синтаксически
  разобранных учётных записей. Никаких имен, challenge, H1/H2,
  session, password, raw body. Даже успешный результат называется
  `USER_LIST_COMPLETENESS_NOT_VERIFIED`.
- `tools/build_t202_readonly_probe.sh`: build-only в игнорируемый
  `build/t202-readonly-probe` с `chmod 700`; во время сборки
  запускает только локальный `--dry-run`.
- `tools/test_t202_readonly_probe.py` + review whitelist
  `firmware/esp32s3/tests/host/run_t202_readonly_probe.sh`.
  Не использует пароль, не устанавливает соединений, не запускает
  `--allow-live` при наличии TTY.

## Результаты выполненных команд

| Проверка | Фактический результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_t202_readonly_probe.sh` | **8/8** Python test-groups PASS, ASan/UBSan + Clang Analyzer PASS |
| H01–H09 из предварительного oracle | Covered in host parsing/TTY tests; 8 групп с граничными и множественными негативными подслучаями |
| Запуск native `--dry-run` без endpoint | Exit 0, `DRY_RUN_NO_ENDPOINT`, no credentials/network |
| Запуск native `--dry-run` с синтаксически допустимым private IP/CA path | Exit 0, `DRY_RUN_SYNTAX_OK`; реальный CA не проверялся |
| `sh tools/build_t202_readonly_probe.sh` | PASS, локальный исполняемый файл `build/t202-readonly-probe`, 90 224 bytes, mode `700` |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | **19/19 PASS** |
| `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty` | **26/26 PASS**, 25 host runners + одна сборка ESP-IDF v5.5.6 |
| `git diff --check` (до финального коммита) | PASS |
| Образ диагностической S3 прошивки | 204 720 B, `main.c` не изменён |
| Wi-Fi/ESP32/UART/Flash/eFuse/NVS/Dahua/Telegram/Tailscale live | **NOT RUN** |

Полный auto-test JSON на Mac (исключён из Git):
`build/s3-autopilot/report-20261103T173042Z-19439.json`.
Поля `overall=PASS`, `results=26 PASS`,
`hardware_hil=NOT_RUN`, `esp32s3_monitoring=NOT_VERIFIED`.
README, STATUS и TASKS содержат ограничения без реальных секретов.

### Найденная проблема и исправление

Первый запуск проверки обнаружил **RED**: macOS `inet_pton`
принял `010.1.1.1` как адрес допустимой частной сети.
Это недопустимо для строго канонического маршрута без
дополнительной неоднозначности. Добавлена проверка четырёх
десятичных октетов, запрет ведущих нулей, проверка 0..255,
затем `inet_pton`; исходный негативный тест сохранён.
Повторный прогон — **GREEN 8/8**. Никакие критерии не смягчены.

## Self-review и ограничения

- **P0 / BLOCKED:** неизвестно, поддерживает ли конкретный
  DHI-XVR5104C-S2 HTTPS с доступным, проверяемым сертификатом.
  Ранее обычный HTTPS/TCP443 был недоступен в одной сетевой точке;
  это не доказывает отсутствие HTTPS на всех портах/всех firmware.
- **P0 / BLOCKED:** ранее Tailscale VPN и маршрут /32 к XVR не были
  подтверждены на Mac. Старый `HEAD /` по HTTP не означает
  успешный RPC2 login. Нельзя утверждать, что устройство доступно
  сейчас, поскольку реальных запросов в этом этапе нет.
- **P0 / BLOCKED:** HTTP Default-MD5 challenge-response в общей LAN
  не обеспечивает подлинность/конфиденциальность транспорта. Продукт
  **не** выполняет HTTP fallback и не предлагает `--insecure`.
  Если HTTPS невозможен, потребуется изолированный защищённый стенд
  и отдельное принятие рисков до любых секретов.
- **P0 / BLOCKED:** реальная версия firmware/методы/права test-user,
  полнота user-list и `validated_complete` остаются неизвестными.
  Результат RPC2 `UNVERIFIED` **не** разрешает baseline, ACK,
  удаление аккаунтов или производственный мониторинг.
- **P1:** native инструмент — диагностический, не сертифицированный
  production crypto/SDK; фактический успешный TLS handshake, сценарии
  ошибки CA, неправильного пароля, session и logout с XVR не запускались.
  Нет независимого security review.
- **P1:** transient password/proof хранится в RAM до очистки, не
  заявлять абсолютную защиту от компрометации самого Mac.
- **P1:** нет защищённого owner provisioning/Flash, FR-01 Wi-Fi
  восстановления без reboot и Dahua HIL на ESP32-S3.

## Критерии следующего разрешённого шага

1. Подтвердить на **своём** DHI-XVR5104C-S2 его точную firmware/build,
   наличие HTTPS и CA/cert hostname (без публикации адреса, серийного
   номера или секретов) и доступность по контролируемому LAN/VPN.
2. Создать отдельную тестовую **read-only** учётную запись с
   минимальными правами на просмотр пользователей (если firmware
   поддерживает). Не использовать admin для начальной проверки.
3. Только после согласования сетевой защиты и риска разрешить один
   интерактивный `--allow-live` на Mac. Пароль вводится непосредственно
   на Mac; никогда не вставлять в чат, shell history, Git или отчёты.
   Затем изучить строго обезличенные доказательства формата и
   убедиться, что logout/полнота подтверждены на *этом* firmware.
4. Отдельно повторить на целевом DHI-NVR2216-I; результаты XVR
   не заменяют его контракт. Auto-delete остаётся OFF.

**Итог:** T202-H1 HOST PREFLIGHT PASS, **REAL AUTH NOT RUN**;
переход к live T-202 обусловлен условиями выше.
