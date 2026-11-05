# S3-TGCM6 — независимый негативный oracle

Дата: 2026-11-05; до написания кода. Host-only. Исходные файлы TGCM5 не переписываются.

| ID | Воздействие | Ожидание |
| --- | --- | --- |
| F01 | Канонический символический manifest, без BLOCK_KEY | TEMPLATE_VALID; release BLOCKED, exit 0 |
| F02 | Флаг release/device operation=true | TEMPLATE_INVALID, exit 2 |
| F03 | Любой физический block_id, конкретный device ID или key digest | TEMPLATE_INVALID |
| F04 | KEY_PURPOSE USER объявлен пустым/готовым к прожигу | TEMPLATE_INVALID |
| F05 | Дубликат роли / чужой purpose / неверное число ролей | TEMPLATE_INVALID |
| F06 | Read-protect=true для SB digest | TEMPLATE_INVALID |
| F07 | Read-protect=false для XTS/HMAC | TEMPLATE_INVALID |
| F08 | Пропущенная purpose/write lock | TEMPLATE_INVALID |
| F09 | Неизвестное поле/тип/схема или duplicate JSON key | TEMPLATE_INVALID |
| F10 | Неверная linked TGCM5 config/испорченный TGCM5 | TEMPLATE_INVALID; ничего не менять |
| F11 | --require-release при валидном шаблоне | exit 3, release BLOCKED |
| R01 | Нет snapshot/floor/аутентификации | STOPPED / UNKNOWN_MODEL |
| R02 | floor во Flash/NVS или SECURE_VERSION | STOPPED / NO_INDEPENDENT_FLOOR |
| R03 | authentic snapshot gen 4, mock floor 5 | STOPPED / ROLLBACK_DETECTED_MODEL |
| R04 | authentic snapshot gen 6, mock floor 5 | STOPPED / UNANCHORED_FUTURE_MODEL |
| R05 | authentic snapshot gen 5, mock floor 5 | STOPPED / MODEL_MATCH, не production PASS |
| R06 | tampered/invalid tag при равных счетчиках | STOPPED / AUTH_FAILURE_MODEL |
| R07 | счётчик bool, отрицательный, overflow, неверный тип | STOPPED / INVALID_INPUT_MODEL |
| R08 | Replay полного (snapshot,floor) к старому равному значению | MODEL_MATCH (документированная слабость при откате floor), ни при каких условиях не admission |
| R09 | partial writes до/после floor advance | STOPPED; нет автоматического ремонта |
| R10 | Переданные «hardware_verified=true», request release | Структурная ошибка; модель не принимает поля успешной hardware аттестации |
| R11 | Повторная проверка TGCM5 / TGCM4 регрессии | PASS только в фактических пределах; release BLOCKED |

Запрещены устройства/serial/esptool/eFuse/Flash/NVS, HIL, сетевые обращения и использование реальных owner credentials. В отчетах — только тестовые численные значения, не реальные идентификаторы/ключи.
