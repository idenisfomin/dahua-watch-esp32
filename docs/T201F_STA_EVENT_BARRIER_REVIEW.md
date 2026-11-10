# T201-F review

2026-10-31. Отдельная самопроверка, не независимый аудит.

P1: marker-only воспроизводимо даёт false ONLINE. Отклонён.
P1: сильный кандидат использует source epoch и quiet oracle, которых SDK
не предоставляет. Нельзя подключать его к реальным callbacks без доказательства.
P1: atomic gate не защищает begin/inflight от конкурентного close. Тесты
сериализованы; настоящая многопоточность BLOCKED, не объявлена безопасной.
P1: незаметная потеря события оставляет окно доверия до lease expiry;
невозможность ложной готовности при скрытой потере не доказана.
P2: recreated lifecycle — счётчик, не malloc/free SDK. Нет доказательства
UAF/double-free реального lifecycle, несмотря на чистые ASan/UBSan.
P2: producer ID диагностический; публикация, регистрация и cleanup ошибки
частично сведены к generic fault; точные SDK call sequences не моделируются.
P2: границы uint64 time/epoch rollover и полноценная отмена I/O не проверены.

Проверены bounded массивы, memmove при dequeue, duplicate close,
запрет reconnect при pending operations и deadline, неизменность production.
Результат: полезный исследовательский контрпример и условная модель liveness,
но неполная приёмка всего прототипа F. Требуется закрыть BLOCKED матрицу.
