# M2A independent verification oracle

Before implementation.

1. Success is only HTTP 200 + fully received JSON with exactly
   one ok=true and a valid result Message with message_id>0 and
   matching chat.id; never ACK merely from HTTP status.
2. All errors, timeouts, missing or malformed data => NOT_DELIVERED
   for S3-M1; baseline unchanged and same token pending.
3. A successful verified response advances only the matching pending
   event; multi-event baseline advances after the last ACK.
4. Exactly one call per explicit delivery; no automatic retry inside.
   Network loss during HTTP might create an uncertain delivery,
   so any later retry could duplicate (not an exactly-once claim).
5. The ESP32-S3 laboratory main remains disconnected from Wi-Fi,
   Telegram, Dahua and C3, no credentials or Flash writes.
