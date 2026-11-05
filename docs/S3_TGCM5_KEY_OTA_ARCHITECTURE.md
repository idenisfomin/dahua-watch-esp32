# S3-TGCM5 — factory key roles, OTA/recovery architecture (candidate)

2026-11-05. **DESIGN ONLY; NOT A BURN MANIFEST.** No concrete BLOCK_KEY index, key bytes, customer ID, device serial, command to burn, signature or enabled security build option is specified.

## Trust boundaries
- Factory operator, physical board, signing infrastructure, customer's Telegram owner, Dahua LAN and update source are distinct trust domains.
- ESP32-S3 has six 256-bit eFuse key blocks. A KEY_PURPOSE=USER label does not establish that a block is empty, free or safe to burn.
- Planned roles: Flash XTS-AES-128 (1), existing-only NVS HMAC_UP (1), enrollment HMAC_UP (1), SBv2 digest0/1/2 (3). Total 6/6 **only if all six blocks are verified available**, which is NOT established.
- Flash XTS-AES-256 would consume 2 and make this full three-digest plan 7/6: reject, don't silently sacrifice a HMAC role. An independent AEAD/rollback key may require an additional role: this full allocation has NO SPARE, so alternative architecture or smaller digest plan requires a new ADR.
- XTS and HMAC secret blocks require read protection and purpose/write locks; Secure Boot digest(s) must remain readable with write protection. Secure Boot lock ordering matters because RD_DIS can become locked. A signed factory manifest must first prove actual hardware block state and authorize each irreversible transition separately.
- Rotating/revoking signing keys requires enough valid digests, custody and recovery path. A digest slot is not a ready-to-use private key. No private signing key on the ESP32 or in Git.

## OTA candidate
- 16 MiB only, table offset 0x10000 (larger bootloader budget than 0x8000), data nvs, otadata, guard_sec, phy_init, ota_0, ota_1.
- Candidate OTA slots 0x700000 bytes each. This is a capacity proposal, not a measured signed application size or compatibility proof.
- No factory/test partition: ESP-IDF firmware anti-rollback has restrictions on factory/test image selection. Initial OTA_0 boot and uninitialized otadata behavior must be verified on a nonproduction spare device.
- Review actual signed bootloader length and 0x10000 table gap; compiled artifact sizes and signed signature blocks, OTA image status handling and power-loss recovery need independent verification.
- Release path (future): trustworthy signing custody -> authenticated HTTPS OTA (CA and hostname) -> image signature validation -> write inactive slot -> reboot -> self-tests -> confirm valid or rollback to still allowed security_version. Recovery must account for keys revoked and eFuse version bounds. None of this is implemented in current app_main.
- SECURE_VERSION eFuse anti-rollback is a *firmware image version* gate, not a trusted monotonic floor for Telegram owner/cursor/pause. A valid older Flash snapshot of application data can remain valid without a separate protected store/floor.
- Flash Encryption and NVS Encryption are separate mechanisms. The HMAC NVS guard_sec partition is not decrypted through a generic encrypted CSV flag. No plaintext fallback or auto key provisioning.
- Production security options must NOT be applied to the current diagnostic firmware in this phase because bootloader first boot may perform irreversible eFuse operations.

## Failure modes and obligations
1. Reflashing a single-app build using an OTA layout: **forbidden** until migration strategy with complete flash ranges and recovery is approved.
2. Invalid/partial owner/cursor/pause records: stopped; no automatic repair/erase, no Telegram poll.
3. Compromised signing key: key revocation may brick the remaining update path if rotated without proof. Test with separate sacrificial board and signatures.
4. Corrupted otadata, interrupted OTA, insufficient space, old signed image, missing trust anchor, network reset: separate HIL matrix.
5. HTTP Dahua remains susceptible to LAN MITM; SB/FE/TLS Telegram do not protect Dahua HTTP.
6. Unknown contents of KEY_PURPOSE=USER eFuse blocks: **hard stop** before provisioning.

## Status
Only intended assignments and offline layout are modeled. Hardware slot availability, per-device manifest, signing/recovery, HMAC NVS, authenticated state/floor, OTA anti-rollback and production admission are BLOCKED. No production configuration is enabled.
