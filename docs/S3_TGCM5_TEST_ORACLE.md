# S3-TGCM5 — independent offline test oracle

Prepared 2026-11-05 **before** validator implementation. No automatic hardware operations.

| ID | Input | Expected |
| --- | --- | --- |
| V01 | Intact candidate profile + partition layout | STRUCTURE_VALID / RELEASE_BLOCKED, exit 0 |
| V02 | Explicit release_requested=true | STRUCTURE_INVALID / RELEASE_BLOCKED, nonzero |
| V03 | device_operations_allowed=true | STRUCTURE_INVALID / RELEASE_BLOCKED, nonzero |
| V04 | XTS256 + 2 HMAC roles + 3 SB digests | Rejected: 7 required blocks, 6 available |
| V05 | Shared HMAC roles or missing HMAC purpose | Rejected before any call to SDK or serial |
| V06 | Overlapping guard_sec/otadata | Rejected |
| V07 | Data outside 16MiB Flash or offsets below table | Rejected |
| V08 | OTA app not 0x10000 aligned or unequal slots | Rejected |
| V09 | Missing guard_sec, missing otadata, factory/test app | Rejected |
| V10 | otadata size != 0x2000 or no guard_sec(data,nvs) | Rejected |
| V11 | Unknown profile schema/key or malformed numeric value | Rejected |
| V12 | Missing CSV/JSON | Rejected; no network or device access |
| V13 | SDK partition generator on candidate, offline | Parses both ota slots and guard_sec |
| V14 | Current sdkconfig does not enable security | Never upgrades profile status; RELEASE_BLOCKED |
| V15 | --require-release on structurally valid profile | Nonzero, RELEASE_BLOCKED |
| V16 | Mutate filename to path traversal or symlink external file | Rejected; no external input file read |
| V17 | Conflicting/encrypted guard_sec data partition | Rejected; NVS encryption is separate |
| V18 | Unrecognized partition row/flag, duplicate label | Rejected |

Zero hardware commands by design: validator reads only JSON/CSV under its profile directory and optional local sdkconfig status, never calls esptool, espefuse, idf.py flash, serial, NVS, network or device.
Test success is evidence of **syntax/invariants only**, not actual production security. Any failing negative oracle requires investigation, not relaxed assertions.
