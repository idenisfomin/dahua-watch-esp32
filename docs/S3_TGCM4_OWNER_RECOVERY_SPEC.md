# S3-TGCM4 — owner authorization, protected load and reboot recovery
Дата: 2026-11-04. ТЗ до реализации. Base: 2a561de.
Статус: offline development; аппаратные security и Telegram NOT RUN.

## Подтверждения и противоречия
Git clean, lab/s3-tgcm3-provisioning-preflight-20261104. ESP-IDF
v5.5.6; SDK clean. TGCM1 decoder/worker, TGCM2 loop/cursor/service,
TGCM3 bootstrap/owner store реально есть. app_main diagnostic.
Security flags OFF; single-app CSV содержит nvs/phy_init/factory,
guard_sec отсутствует. TGCM2 preflight проверяет flags/partition,
но НЕ факт secure NVS initialization: это исправляемый пробел.
TGCM3 не аутентифицирует владельца, commits owner/cursor раздельны.
BOOT/RST указаны в старом STATUS по фото; GPIO/электрика/дребезг
и текущая идентичность платы NOT VERIFIED. Сегодня подтверждён лишь
USB character device metadata; serial не открывается.
SECURITY_PRODUCTION_PLAN содержит C3/rev/4MB и optional deletion:
для S3 эти параметры неприменимы; действуют PRD FR-11 и S3 ADR.
ARCHITECTURE содержит историческое "cursor не реализован" и PSRAM
не тестировалась; это не текущее описание TGCM2/исторических HIL.

## Границы
Без flash/reset/erase/eFuse, настоящих секретов, Telegram/Dahua API.
app_main, sdkconfig и partition layout не активировать.
Сеть, защищённый factory key provisioning и аппаратный physical verifier
не имитировать готовыми. Offline acceptance не означает release admission.

## A — авторизация: протокол и проверяемое ядро
Не first-message-wins. Предварительно доверенный локальный оператор
устанавливает ожидаемую пару user ID/private chat ID и hash конфигурации.
Физический канал: предполагаемый BOOT после старта приложения, затем
USB maintenance на доверенном Mac; это проект, BLOCKED до схемы/измерения
GPIO и HIL. RST не авторизация, serial attach сам по себе не proof.
Не добавлять GPIO/датчик, которых не проверили.

Каждый экземпляр получает отдельный случайный 256-bit enrollment key
через отдельно разрешённый factory process. Ключ HMAC_UP в read/write
protected eFuse; отдельный от NVS-HMAC и Flash Encryption. Копия enrollment
key выдаётся владельцу по защищённому офлайн-каналу, не Telegram/логи/Git.
Симметричный ключ требует защиты копии на Mac; альтернативная подпись
owner public key — отдельное решение, не скрытая замена.

Challenge transcript фиксирован: domain/version (8 B), per-device ID (16),
nonce (32), generation/u64 LE, expected owner/u64 LE, chat/u64 LE,
SHA256 canonical config (32). Итого 112 B.
HMAC-SHA256 через esp_hmac_calculate; constant-time tag compare.
Временное окно 120 s по monotonic clock, максимум 3 попытки, fail closed
при rollback/overflow времени, ошибке crypto, revoke physical window.
Успех/отмена/expiry consume session и стирают transcript. Новая сессия
только после нового physical admission; reboot старую сессию не возобновляет.
Лимит на boot не является durable rate limit: физический admission нужен
после каждого reboot; 256-bit secret исключает практический online guessing.

Nonce источник: esp_fill_random только при документированной активной
энтропии (RF или bootloader_random_enable с соблюдением ADC/RF ограничений).
Никаких MAC address/time/rand() как секрет или nonce.
Ядро получает nonce/physical admission от внешнего verifier и потому
само не даёт production admission. HMAC adapter compile-only, без eFuse write.
Config hash связывает token+IDs+generation+initial cursor+paused policy;
изменённая конфигурация требует новой сессии. Настоящий Telegram sender
подтверждается через TLS getUpdates отдельно от proof владения устройством;
pair должна совпасть с локально одобренной. Аккаунт/бот/группа не подменяют
эту пару. Токен и proof не пересылаются в чате.

## B — protected storage
Secure Boot v2, Flash Encryption RELEASE и HMAC NVS Encryption — необходимые
ворота. Проверить существующую HMAC key purpose и protection в factory HIL.
NVS-XTS даёт encryption, не AEAD и не независимый anti-rollback.
Ни generation в той же Flash, ни NVS CRC не являются доверенным floor.
Release остаётся BLOCKED до authenticated storage/floor ADR + HIL.

Добавить private lifecycle marker только после successful protected NVS
initialization; обычная init или одни Kconfig flags не должны открыть gate.
Single owner, никакой параллельной init/deinit guard_sec. Не вызывать init
из preflight/read. Повторная init не должна принять ранее plaintext instance.
Никакого erase, key generation, plaintext fallback.

Сохранить TGCM3 owner bundle/token и TGCM2 cursor без изменения wire schema.
Добавить отдельную owner/generation-bound pause запись (только stopped=true),
commit/close/reopen/readback; idempotent repeated pause не пишет снова.
Отсутствующая/невалидная pause запись запрещает boot-load и командный допуск.
Первичная настройка должна сохранить остановку ДО credential/cursor;
частичная настройка не разрешает ни сеть, ни удаления.
Три ключа не atomic transaction; автоматически достраивать/затирать
неполный набор запрещено. Recovery требует локальной reauthorization,
проверки trusted generation и отдельного согласования NVS changes.
Реальный auto-delete safety controller должен применить stop/drain ДО
durable pause callback; запись alone не останавливает RPC. В TGCM4 не
подключать callback к реальному удалению и не обещать его остановку.

## C — boot-load/recovery
Сначала gate, затем owner в очищаемый scratch, cursor с exact owner/gen,
pause с exact binding. expected binding поступает из trusted provisioning,
не из самого загружаемого blob. Token публикуется только после всех проверок;
при любой ошибке output/scratch очищаются, stopped=true по умолчанию.
Cursor >= verified_initial_cursor; меньший блокируется. На любом boot
удаления остаются stopped до отдельного safety admission, resume нет.
Missing/corrupt/partial/mismatch/ambiguous commit => BLOCKED, без repair write.
NVS set может записать данные ДО commit/ошибки: тестировать оба исхода.
Offset растёт только после effect, verified send ACK и durable cursor readback.
Повтор /pause idempotent; неоднозначный send может дублировать только ответ.
Сбой cursor => sticky FAULT, следующий fetch запрещён; reboot читает
последний проверяемый record. Valid rollback всей Flash пока P0 BLOCKED.

## D — Telegram dependency gate
Существующие /start,/help,/status,/users,/alerts,/mode,/pause regression.
TLS CA+hostname; timeout/bounded buffers/no redirects/no debug token logs.
Recheck hardware gate на poll и перед сетевыми callbacks; gate failure
полностью блокирует команды и доступ к секретам.
CONNECTED/GOT_IP не admission. Existing owner epoch лишь внешний контракт:
реальный socket revoke/drain + FR-01 no-reboot recovery BLOCKED.
Не запускать app_main/task, не регистрировать меню и не вызывать Telegram.

## Приёмка
A: fixed transcript, proof positive/negative, changed field/tag, replay,
3 attempts, expiry/cancel/clock faults/physical revoke; hardware proof NOT RUN.
B: no NVS access при gate OFF/marker absent; pause bound/idempotent/readback.
C: load success и каждый partial/corrupt/owner/gen/cursor/pause failure;
output wipe и zero network callbacks; pause survives simulated reboot.
D: TGCM1–3 regression + runtime gate loss stops service, no premature offset.
Host unit+synthetic integration+ASan/UBSan+Clang Analyzer; IDF v5.5.6
compile objects/build/size; full reviewed S3 Autopilot; Git diff/secret scan.
Отдельный review; документировать actual limits. Стек/heap TLS на hardware
NOT RUN; статические размеры не выдавать за runtime memory.
Точная финальная ветка/commit, clean tree; push не требуется.

## Официальные источники и локальная проверка
ESP-IDF v5.5.6: components/nvs_flash/src/nvs_api.cpp,
nvs_partition_manager.cpp, components/nvs_sec_provider,
components/esp_hw_support/include/esp_hmac.h.
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/peripherals/hmac.html
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/system/random.html
https://core.telegram.org/bots/api#getupdates


## Уточнение canonical configuration и cutover
Canonical config hash input: ASCII TGCM4-C1 (8 B), generation/user/chat/
initial_cursor (каждый u64 LE), stopped (один байт 1), token length
(u16 LE), ровно token length байт ASCII token без NUL. SHA-256;
hash вычисляет будущий защищённый onboarding coordinator, не чат.
Этот coordinator и источник entropy/physical admission НЕ реализованы
в TGCM4. Запрет публиковать enrollment secret или config hash/tag в логах.

Initial cursor не выбирать произвольно и не получать offset=-1.
В будущем отдельный setup-poller использует offset=0, явно разбирает
pre-binding updates, проверяет строго ожидаемого private sender и
одноразовую сессию. До cutover нет авторизованных рабочих команд.
Cutover update и все предыдущие entries должны получить определённый
результат (binding/неавторизованный reject) до сохранения initial cursor;
последующие команды обрабатываются обычным loop последовательно.
Нельзя брать просто max(update_id) пачки и пропускать команды после binding.
Реальный setup-poller и trusted generation anchor остаются BLOCKED.
