# FR-01 oracle, записан до реализации

2026-11-02. Это заранее определённые требования и проверяемые контрпримеры,
не независимый внешний аудит и не hardware proof.

1. Настоящий diagnostic controller: создать old GOT до DISCONNECT, доставить
   его после DISCONNECTED→MARK/ACK→CONNECT2. Snapshot stub тот же. Ожидаем
   validated=1 при source UNKNOWN. Тест PASS, если демонстрирует недостаточность
   phase/snapshot/ACK для source correlation; transport по-прежнему CLOSED.
2. Budget coordinator: пустой/повреждённый ledger не разрешает ни connect, ни reboot.
3. Доверенное начальное consumed=0: запрашивает persist consumed=1. До ACK нет
   permit. ACK не является Wi-Fi event ACK. После 5000ms+jitter ровно один permit.
4. consumed 0..5 даёт базы 5/10/20/40/80/160s, jitter0..25%; после шестого слота
   следующая загрузка SAFE_OFFLINE. GOT/дубликаты/ACK не пополняют бюджет.
5. Persist error или 2s ACK timeout → SAFE_OFFLINE. Late ACK не отменяет отказ.
6. Connect return error → SAFE_OFFLINE; никакого reboot для сокрытия SDK ошибки.
7. Первый CONNECTED/GOT → только IP_UNVERIFIED; нет NETWORK_VALIDATED/gate open.
8. AP absent/потеря/DHCP timeout (30s от permit) → RECOVERING с очищенными flags.
9. Auth failure и intentional stop → SAFE_OFFLINE без reboot storm.
10. Поздние/повторные CONNECTED/GOT/LOST не оживляют терминальный boot; одна loss
    не продлевает deadline. Перестановки могут деградировать, но не открыть gate.
11. RECOVERING: только подтверждённый drain/stop успех и оставшийся бюджет дают
    один REBOOT_REQUEST; false/5s timeout→SAFE_OFFLINE. SDK операции тут не исполняются.
12. Crash до persist ACK — следующему boot передаётся либо старое, либо committed
    новое значение; ни один permit не выдан до ACK. Crash после ACK до connect
    безопасно теряет слот. Corrupt/missing persistence никогда не rearm.
13. Смена IP/netif значений не участвует в разрешении: интерфейс coordinator их
    не принимает, поэтому не может доказать DHCP. Реальное получение IP NOT RUN.
14. Clock назад, uint64 deadline overflow и invalid input/state → SAFE_OFFLINE.
15. Queue overflow/critical error → SAFE_OFFLINE. Доставка нескольких producers
    остаётся задачей существующего общего controller harness, а не fake RTOS.
16. >=10000 deterministic transitions: permit<=1/boot, budget<=6, constant memory,
    zero transport opens; это policy stress, не successful recovery count.

Обязательная матрица задания: 1 DHCP first, 2 wrong password, 3 no AP, 4 loss
CONNECTING, 5 loss after IP, 6 AP return, 7 same IP, 8 new IP, 9 old GOT after
new attempt, 10 after STOP, 11 late LOST, 12 duplicates, 13 reordering,
14 concurrency, 15 queue overflow, 16 connect/stop errors, 17 DHCP/timeout,
18 long outage, 19 reset during recovery, 20 gate safety.
Каждую строку отчёта разделять на policy/real-controller/HIL. Wrong-password
код причины не равен проверке WPA handshake; simulated boot не равен reboot.
