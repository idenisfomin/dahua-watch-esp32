# Предварительный oracle T201-F

До реализации: marker-only должен провалить безопасность при публикации старого
GOT_IP после ACK. Это ожидаемый контрпример, не PASS безопасности.
Кандидат с quiescence должен разрешать reconnect только после отключения всех
старых producers, завершения созданных событий, DHCP stop, ACK и завершения
старых transport операций. При нарушении контракта producer — FAULTED.
Для source-tagged режима epoch захватывается при создании события, не dispatch.
Неизвестная provenance запрещает ONLINE. Это metadata модели, не API ESP-IDF.
Все stop/connect/disconnect/registration/post/cleanup ошибки закрывают gate.
Timeout на границе deadline закрывает gate; callback не ждёт transport worker.
Очередь 16, pending events 32, recovery deadline 50 ticks, readiness lease 100.
Duplicate connected/IP не создают cleanup, stale loss не отменяет новый сеанс
при доказанной source provenance. Без provenance fail-closed.
Same-pointer и same-IP не влияют на решение. Проверить 10000+ событий и
1000+ успешных reconnect для одного lifecycle и recreation.
