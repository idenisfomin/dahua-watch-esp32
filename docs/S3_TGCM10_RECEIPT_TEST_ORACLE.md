# S3-TGCM10 — негативный oracle ДО реализации

Дата 2026-11-05. Только синтетические данные. Статус OPEN для аппаратного trust anchor.

| ID | Сценарий | Ожидаемая диагностика |
| --- | --- | --- |
| C10-01 | Mock receipt, все контексты, хеш и поколение совпадают | MODEL_MATCH, всё равно STOPPED/BLOCKED |
| C10-02 | Изменён snapshot | DIGEST_MISMATCH или MAC_MISMATCH |
| C10-03 | Generation и counter в receipt не равны | COUNTER_MISMATCH |
| C10-04 | Внешний mock floor выше/ниже snapshot generation | COUNTER_MISMATCH |
| C10-05 | Device/witness ID/nonce не совпадает с ожидаемым | CONTEXT_MISMATCH |
| C10-06 | MAC испорчен или ключ проверки другой | MAC_MISMATCH |
| C10-07 | Старый receipt повторён с новым challenge | CONTEXT_MISMATCH |
| C10-08 | Полный replay старого receipt, snapshot, floor, challenge | MODEL_MATCH — известная граница trust |
| C10-09 | Нет независимого mock floor | FLOOR_UNAVAILABLE_MODEL |
| C10-10 | External mock floor отличается от подписанного | COUNTER_MISMATCH |
| C10-11 | Неверные ID/размеры, bool вместо int, overflow, неправильный snapshot, nonce/hash/mac type | INVALID_INPUT, без traceback |
| C10-12 | Не Receipt объект, неполная структура | INVALID_INPUT |
| C10-13 | Повтор receipt с той же challenge в процессе | MODEL_MATCH; нет durable replay cache |
| C10-14 | Mock issuer подписывает старую пару generation/floor | MODEL_MATCH — MAC не доказывает monotonicity |
| C10-15 | Не импортируются ESP-IDF/NVS/serial/network/Dahua/Telegram | Offline code review |
| C10-16 | TGCM5–9 host regression, TGCM4 ASan/UBSan/Clang, диагностический build | PASS только после запуска |

Общие неизменяемые поля каждого ответа: policy=STOPPED, poll=NO_POLL, delete=NO_DELETE, ack=NO_ACK, release=BLOCKED, evidence=SYNTHETIC_ONLY. Ключ и результат MAC являются **моделью**, а не криптографическим доказательством от аппаратного устройства.
