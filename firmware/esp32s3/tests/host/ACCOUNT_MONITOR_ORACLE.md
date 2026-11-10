# S3-M1 independent state-machine oracle

Written before implementation.

- Baseline absent => no detection, no implicit trust of unknown users
- Explicit approval and full snapshot required
- Incomplete/error/zero/duplicate snapshot => no baseline change
- Added guest => one pending ADDED
- Failed send => pending unchanged, no baseline commit
- Invalid/double/stale ACK => pending unchanged
- Successful matching ACK => baseline advances ONLY when entire delta delivered
- 2 changes => 2 ACKs before baseline commit
- Pending snapshot cannot be replaced by a second observation
- Group/case changes create CHANGED, name removal creates REMOVED
- No automatic Dahua user deletion; no account mutation APIs
- No NVS/Flash, reboot loses queue (must not claim durability)
- Synthetic `validated_complete=1` is a test oracle only: existing parser outputs 0
