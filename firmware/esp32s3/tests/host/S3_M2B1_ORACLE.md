# S3-M2B-1 independent oracle — recorded before implementation

Single-owner model atop `s3_account_monitor` authoritative pending.

1. One pending event => one ticket, only a matching completed
   and retired operation may ACK that M1 event.
2. Wrong ticket, duplicate complete, cancel or expired inflight
   must not advance baseline.
3. Failed delivery => bounded backoff 1/2/4/8/16/32/60s.
4. A ninth send is blocked after 8 failures; pending kept.
5. Revocation is distinct from I/O retire; no new claim until
   matching retiring completion, even if elapsed >15s.
6. Success without matching retiring completion => no ACK.
7. Late success after revocation => cannot ACK, even with retire.
8. Clock rollback/overflow/ticket wrap => terminal fail closed.
9. If two M1 events exist, one success must not commit baseline.
10. Unproven snapshot => M1 rejects; no active monitoring.
11. Reset -> all RAM state lost; durable property NOT VERIFIED.
12. No credentials, Wi-Fi/Telegram traffic, Flash, eFuse or
    hardware side effects in M2B-1.
