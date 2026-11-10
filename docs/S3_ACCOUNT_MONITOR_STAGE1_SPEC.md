# S3 monitoring — Этап S3-M1: подтверждаемая транзакция account alerts

Дата: 2026-11-03. Ветка: `lab/s3-account-alert-transaction`.
Исходная база: `fe1df2e`. Документ фиксирует критерии ДО реализации.

## Входные факты и проблема

- `firmware/esp32s3/main/main.c` выполняет только диагностику
  PSRAM; ни Wi-Fi, ни Dahua, ни Telegram там не запускаются.
- `dahua_snapshot_parse` всегда устанавливает
  `validated_complete=0`: распознанный JSON ещё не доказывает,
  что это полный список регистраторских аккаунтов.
- У текущей S3 нет защищённого provisioning и доверенного
  постоянного хранилища. Ни секреты, ни клиентские endpoints
  не разрешается вшивать в Git/Flash.
- На C3 (которую не меняем) после Telegram failure возможен
  переход baseline, скрывающий событие.

## Цель

Создать **чистый C11** компонент для будущей S3:
только подтверждённо полные снимки, явное одобрение начального
baseline, определение добавления/удаления/изменения аккаунтов
и последовательная доставка без преждевременного commit.
Никакого удаления пользователей; это отдельный read-only
контракт будущей интеграции. Компонент должен быть скомпилирован
в S3 ESP-IDF, но **не вызван из `app_main`** до настоящего
full-snapshot verifier, Telegram HTTPS sender, защищённого
provisioning и network-owner.

## Контракты и состояния

- Начало: UNAPPROVED (нет baseline); `approve_baseline`
  требует `owner_approved=true` и `validated_complete=1`.
  Этот флаг — подтверждение вызывающего кода, а не доказательство
  личности владельца. Пока нет проверенной внешней аутентификации,
  API не может использоваться для production.
- Снимок: 1–64 аккаунта, name 1–31 ASCII
  [A-Za-z0-9_.-], уникальность без учёта регистра,
  `group` пустой либо 1–47 printable non-control bytes.
  При неверном/неполном снимке отказ без изменения baseline.
- `observe` сверяет старый и кандидатный полный snapshot.
  Различия: ADDED, REMOVED, CHANGED (включая смену регистра
  имени или группы). Max 128 событий. Cоставляется транзакция
  RAM-only; ни baseline, ни allowlist не обновляются.
- `peek` возвращает копию первого не ACK-события
  с монотонным локальным token. `ack(delivered=false)`,
  неверный/старый token не двигают курсор. Только
  `ack(delivered=true)` для совпавшего token переводит
  событие в delivered. **Только после последнего ACK**
  baseline заменяется candidate атомарно по логике owner.
- При pending `observe` нового snapshot обязан вернуть BUSY,
  не перезаписав текущие события. Отправитель должен
  выполнять повторы и ограничивать их по времени.
- Overflow/token exhaustion -> fail closed: old baseline
  сохранён, никаких тихо отброшенных изменений.
- RAM-only: после reset очередь потеряна, сохранённого
  baseline нет. **FR-09 не выполнено**; на перезагрузке
  нельзя объявить работу мониторинга активной до
  повторной аутентифицированной инициализации.
- Все вызовы из одной FreeRTOS owner task;
  структура не рассчитана на одновременные writer calls.

## Независимый oracle до кода

1. UNAPPROVED -> observe NOT_READY; approve(false) FAIL;
   approve snapshot с completeness=0 FAIL.
2. Approved `admin/operator`, same snapshot -> UNCHANGED.
3. Дополнен `guest` -> одно ADDED, baseline не меняется
   после failed delivery; busy не перезаписывает событие.
4. Повторные false ACK и ошибочные token -> то же событие.
5. True ACK соответствующего token -> commit после
   последнего события, повторный snapshot UNCHANGED.
6. 1-й pending ADDED, 2-й REMOVED -> commit только
   после двух подтверждений; имена правильные.
7. Group или case change -> CHANGED; дважды наблюдение
   одной группы не создаёт события.
8. Invalid/duplicate name, 0/65 counts, missing terminator,
   invalid group, empty/partial snapshot -> REJECTED.
9. Baseline нельзя подменить вторым `approve`.
10. False ACK не означает доставку Telegram.
    Telegram HTTP status 200 без JSON `ok=true` не
    является delivery ACK (обязанность будущего sender).
11. Модель не теряет baseline при queue capacity check
    и не выдаёт исходный список за allowlist.
12. Ресурсы: фиксированная RAM, без malloc в компоненте,
    никаких SDK/API/USB/Flash/credentials.

## Проверки

- Host GCC/Clang C11; ASan/UBSan; негативные сценарии;
  `clang --analyze`; ESP-IDF v5.5.6 build/size.
- Регрессии: существующие S3 snapshot, RPC2, Wi-Fi и FR01 P6.
- Проверить `git diff --check`, отсутствие новых
  plaintext secrets, исходный C3 и работающую S3 не менять.
- Аппаратный Wi-Fi/Dahua/Telegram: **NOT RUN** до следующего
  этапа; ни прошивка, ни reset, ни рабочий Dahua не трогаются.

## Следующий обязательный этап

Проверить полный ответ `userManager.getUserInfoAll` для
конкретной Dahua/firmware с границами пагинации; реализовать
подтверждение полноты (сейчас нет). Затем спроектировать
аутентифицированное provisioning S3, HTTPS Telegram sender
с проверкой CA+hostname+Bot API `ok=true` и bounded outbox
с persist/rollback. Только после этого интегрировать
Wi-Fi/Dahua/TG в `app_main` с HIL на реальном устройстве.
