# TGCM8 — factory provisioning preflight (ТЗ + oracle до кода)

Дата: 2026-11-05. Вход TGCM6 + TGCM7. Статус: **символический preflight, не реальное provisioning**.

## Цель
Независимо проверять непротиворечивость *пустого* factory evidence bundle и последовательность будущего provisioning без реального eFuse inventory, signing keys, device IDs, разрешений, операций записи или eFuse programming manifest. Сохранить recovery-first принцип.

## Инварианты
1. Чтение только заранее известных локальных JSON/CSV путей; никаких произвольных filename args, URL, exec, serial/network. Никаких реальных номеров BLOCK_KEY или device ID.
2. Все certificate/key/firmware hashes, операторские подписи и per-device proof до выбора безопасного хранилища и процедуры не включать: `null` и `NOT_VERIFIED`. Отдельные key-role полиси наследуются из TGCM6.
3. Factory phases имеют документированный порядок: INVENTORY -> KEY_CUSTODY -> RECOVERY_READY -> PARTITION_IMAGE_REVIEW -> TWO_PERSON_APPROVAL -> OPTIONAL_PROVISION. **Последний шаг запрещён**; даже модельное прохождение первых фаз не даёт разрешения burn.
4. Если нет доказательства возможности восстановления после security lock, то состояние `HALT_NO_RECOVERY`. Нет физического inventory -> `HALT_NO_INVENTORY`. Нельзя «разрешить» на основании строки/boolean в JSON.
5. Любое изменение boot/download/JTAG/SB/FE/eFuse только в будущем отдельном per-device signed manifest при отдельном согласовании и после HIL на запасной плате.
6. Не перезаписывать TGCM5/TGCM6 и не менять sdkconfig, TGCM4, C3.

## Oracle TGCM8
| ID | Случай | Ожидание |
|---|---|---|
| F8-01 | Пустой factory template | TEMPLATE_VALID / RELEASE_BLOCKED |
| F8-02 | Любой BLOCK_KEY индекс или secret/key digest | INVALID/BLOCKED |
| F8-03 | real_board_id/signature/approval claim | INVALID/BLOCKED |
| F8-04 | Hardware operations / enable security / release=true | INVALID/BLOCKED |
| F8-05 | Missing inventory | HALT_NO_INVENTORY |
| F8-06 | Synthetic inventory seen but recovery=false | HALT_NO_RECOVERY |
| F8-07 | Synthetic proofs all present | MODEL_READY_TO_REVIEW, NOT production authorization |
| F8-08 | Wrong order / attempts to skip recovery | HALT_OUT_OF_ORDER |
| F8-09 | Unknown schema field, JSON duplicate, symlink | INVALID/BLOCKED |
| F8-10 | TGCM6 linked template fails / TGCM5 invalid | INVALID/BLOCKED |
| F8-11 | --require-release | nonzero/BLOCKED |

## Результат
Схема и host preflight проверены; **не** подписан per-device manifest; заводской процесс, ключи и восстановление не реализованы. План будущих операций не исполняется.
