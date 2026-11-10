# Oracle до реализации

Ни GOT_IP, ни ACK, ни одинаковый адрес не открывают transport gate.
Validation snapshot не является source correlation. Loss сбрасывает observed IP.
Unknown provenance остаётся NETWORK_UNVERIFIED. Ошибка/overflow/sequence exhaustion
sticky FAULTED. Повторный start/stop не создаёт ресурс повторно.
Transport gate оставлен отключённым, пока admission/close/inflight протокол
не проверен interleaving scheduler. Host проверяет observer, не ESP-IDF lifecycle.
ACK-only counterexample T201-F обязан сохраняться.
