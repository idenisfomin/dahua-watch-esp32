# S3-N2A — атомарность RAM baseline относительно durable-store ACK (контракт до кода)

Дата: 2026-11-03. База f97c1d6, ветка lab/s3-n1-provisioning-model.
Это **offline** часть N2, НЕ durable outbox и НЕ NVS Encryption.

## Причина

Существующий `s3_account_monitor_ack()` немедленно двигает
baseline после последнего ACK. Если сначала вызвать ACK, а затем
упадёт secure store, перезагрузка может восстановить старый pending
или неконсистентный baseline. Нужен внешний commit protocol.

## Узкое решение

Чистый C11 `s3_n2_checkpoint` с инъекцией abstract
`persist_complete_monitor_state`, без app_main, ESP-IDF,
Flash, heap и реальных credentials. Single owner.

Для initial approve/observe/verified ACK:
1. Live M1 не изменять. Проверить указатели, commit sequence,
   token и полноту. Скопировать live в выделенный вызывающим
   static scratch (структура M1 крупная, не task stack).
2. Применить M1 операцию к scratch.
3. Вызвать injected persist() с целым **кандидатным**
   M1-состоянием и строго следующим sequence.
4. **Только при положительном durable commit receipt**
   заменить live и увеличить commit sequence. При отказе
   live неизменён и system state должен быть DEGRADED.
5. Scratch очищается. Не сериализовать нативную struct
   целиком в реальную Flash: padding, endianness,
   struct layout, bool и поля ещё требуют stable codec.

Контракт persist(): на true запись целого кандидата
атомарно **зафиксирована**. На false результат может быть
неопределённым (питание оборвано между записью/receipt):
runtime НЕ продвигает baseline; восстановление должно
опираться на versioned authenticated journal и recovery.
Host callback имитирует только абстрактную модель.

Store callback обязан контролировать owner, generation,
integrity, cross-boot monotonicity, secret protection.
До реализации такого backend данный компонент нельзя
использовать как production durable ACK.

## Независимый oracle

- Bootstrap M1 без verified snapshot -> reject, no commit.
- Bootstrap persist failure -> live still unapproved.
- Bootstrap persist success -> baseline approved, sequence+1.
- Observe with added guest persist false -> live unchanged.
- Observe persist true -> pending staged, sequence+1.
- Ack(false)/wrong/stale token -> no persist, pending unchanged.
- Ack delivered true but persist false -> pending unchanged.
- Ack true+durable receipt -> pending head advanced, baseline
  replaces candidate only after ALL event receipts.
- Multi-event 2 pending: after first ACK only head changes,
  baseline old; after second ACK baseline updated.
- Sequence overflow, scratch aliases live, NULL persist -> fail.
- Simulated reboot using mock saved state -> pending recovered.
- Fault injection before/after candidate calculation and
  on persist return false; NO silent commit.
- After Telegram acceptance but missing journal ACK may cause
  duplicate after reboot (at-least-once attempt, not exactly-once).
- Actual NVS, secure backend, key protection and real power-cut
  tests **NOT RUN**. All test usernames synthetic.
- Existing outbox M2B still calls M1 ACK directly. Until
  integrated via verified owner transaction and persistent
  retry metadata, full E2E durable alert remains BLOCKED.

## Acceptance

Host C11 ASan/UBSan and clang analyzer, integration with
existing M1, ESP-IDF v5.5.6 compile, regression.
Do not change M1 behavior or production C3.
