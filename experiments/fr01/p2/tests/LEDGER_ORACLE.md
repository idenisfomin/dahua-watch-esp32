# P2 oracle до реализации ledger/slow retry

2026-11-02. Контракт независим от детали реализации; допущения storage отдельно.
P1 oracle и шестислотовая policy остаются историческим экспериментом без изменений.

1. Долгая недоступность AP не вызывает permanent budget fault. В P2 steady mode
   один новый permit после каждого настоящего boot: 30 минут непрерывного uptime
   + jitter0..5 минут, затем successful durable reservation+readback. Ни GOT,
   ни wallclock, ни перезапуск не сокращают полную задержку. После шестой неудачи
   retry slots продолжают обновляться по времени; fast burst не восстанавливается.
2. Один permit на boot. Дальнейший цикл требует настоящего reset adapter; очистка
   объекта его не заменяет. Нет esp_restart/connect/storage adapter в эксперименте.
3. Crash до/в середине записи: можно восстановить старый или новый валидный record,
   но никакой permit ещё не выдан. Crash после commit/до ACK безопасно теряет слот.
4. Один versioned ledger record, checksum, generation, saturated failures <=6.
   Host two-slot store модель контрактного backend; не имитация NVS internals.
   Partial write каждого prefix length должна восстанавливаться old/new или
   SAFE_FAULT, но не давать permit до полного ожидания и новой записи.
5. Storage API error, readback mismatch, ACK timeout2s -> SAFE_FAULT без permit;
   поздний ACK не возобновляет. Ошибка могла произойти после фактической записи.
6. Missing/corrupt обе копии: maintenance SAFE_FAULT. Только явно подтверждённое
   provisioning создаёт initial ledger; не erase/reinit по boot. Одна валидная
   копия допускает recovery с полной boot задержкой. Rollback целой старой
   валидной копии не выявляется checksum: тест ДОЛЖЕН показать этот предел.
7. Replayed ledger не обходит обязательные30min каждого boot. Generation не source
   epoch GOT и не аппаратный monotonic anti-rollback counter.
8. Успешная сеть не обнуляет ledger/интервал. Для выхода из AP-unavailable safe
   state достаточно истечения cooldown и исправных backend/config/drain/reset
   contracts. Для storage corruption/cleanup error нужна repair/reprovision review.
9. Clock regression, deadline/generation exhaustion, unknown format -> safe fault.
10. >=10000 модельных boots при недоступной AP: permits продолжаются, но не чаще
    одного на30min; heap/tasks не растут. Реальное соединение и power-loss HIL NOT RUN.
