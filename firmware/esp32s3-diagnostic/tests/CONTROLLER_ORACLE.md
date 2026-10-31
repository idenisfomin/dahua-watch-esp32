# G1 oracle до изменения кода

Boot без operator commands не вызывает Wi-Fi init/start/connect.
Любая критическая ошибка boot/registration/queue/task/SDK: sticky FAULTED,
никаких последующих опасных SDK calls. Partial resources остаются до reboot,
деструкторы не повторяются (в этой версии вообще не вызываются).
JOIN только после ARM, один lifecycle; CONNECT до JOIN/после STOP/повторный
во время текущей попытки отвергается без SDK calls. После DISCONNECT ждать
наблюдаемого DISCONNECTED; GOT_IP после DISCONNECT/STOP не validated.
ACK на/после deadline не отменяет timeout, даже если queued ранее; это timeout
обработки, а не утверждение о времени SDK. Таймер работает и с timestamp=0.
Потеря event/command записи fail-closed. Saturating dropped не теряет concurrent
increments. Fault не снимается ARM/ACK/GOT. Counter exhaustion fail-closed.
Malformed/extra-field/overlong commands не вызывают SDK и не выводят содержимое.
Credentials временные буферы очищаются; копии SDK/queue RAM не обещаем устранить.
Transport остаётся CLOSED; snapshot/attempt не доказывают source identity.
