# FR-01/P3 — recovery without reboot: independent freshness attestation

Date: 2026-11-02. Branch lab/fr01-p3-fresh-attestation.
Status: RESEARCH / host experiment. FR-01 remains PARTIAL / hardware NOT RUN.

## Scope and confirmed constraints

PRD.md FR-01 requires recovery WITHOUT ESP32 restart and a visible
diagnostic failure. firmware/esp32s3/main/wifi_sta_service.c currently
allows one Wi-Fi connect call per boot; a second call is quarantined.
firmware/esp32s3/main/main.c does not start Dahua monitoring.

ESP-IDF v5.5.6, locally installed at esp-idf-v5.5.6:
- components/esp_netif/include/esp_netif_types.h: ip_event_got_ip_t
  has esp_netif pointer, ip_info, ip_changed; no attempt ID.
- components/esp_netif/include/esp_netif.h: esp_netif_get_ip_info()
  reads live stack if interface UP, but a saved copy when DOWN.
- components/esp_wifi/include/esp_wifi.h: esp_wifi_sta_get_ap_info()
  returns association info or ESP_ERR_WIFI_NOT_CONNECT.
- components/esp_netif/lwip/esp_netif_lwip.c:
  esp_netif_internal_dhcpc_cb posts GOT_IP asynchronously and logs post
  failure. The event is not a completion barrier for DHCP producer tasks.
- Previous actual-controller test reproduced delayed old GOT_IP after
  DISCONNECT, MARK/ACK, CONNECT2 and accepted snapshot with source UNKNOWN.

Thus Wi-Fi association, IP snapshot, GOT_IP, MARK/ACK and equality of
BSSID, IP or netif pointer CANNOT establish a unique attempt epoch.

## Alternative evidence hypothesis, not a proven SDK guarantee

Treat Wi-Fi/IP events as unreliable hints, NEVER as proof.
An owner starts an outbound, fresh, cryptographically authenticated
application exchange AFTER checking the current Wi-Fi association and
nonzero IPv4 of an UP interface. The exchange must bind a new unique
challenge and a new connection to an owner-issued epoch/ticket, check
certificate name/trust (or an explicitly equivalent protocol), and
check response authenticity and challenge binding. No trusted response
means no validated session. Existing HTTP-only Dahua without TLS is
NOT such an attestation endpoint on an adversarial LAN.

This can establish reachability/authenticity of ONE peer at one point
in time; it cannot attest provenance of any old GOT_IP callback, prove
that DHCP belongs to the new attempt, guarantee current connectivity
after the test (TOCTOU), or authenticate HTTP-only Dahua.
A Telegram TLS request is not the same as DVR reachability or success.

Per-operation tokens must be checked again when completion arrives.
All new operations must be serialized through the drain admission owner.
Revoke invalidates current leases, closes admission synchronously in
the owner, and asks actual socket/TLS owners to cancel/retire sessions.
Delayed notifications might revoke a valid new attempt: safe but
possibly very poor liveness. A dropped loss event is NOT equivalent to
proof that Wi-Fi remained connected.

## Host-only candidate state machine (no SDK or transport calls)

OFFLINE -> CONNECTING: owner begins a new software attempt.
CONNECTING -> PROBING: fresh owner-issued probe ticket after BOTH
association and live nonzero IP prechecks (no reliance on event payload).
PROBING -> PROVEN: current matching ticket, positive authenticator
AND challenge response, not timed out. This is a MODEL signal only:
the real authenticator and preconditions are not implemented.
Any loss/stop/queue overflow: invalidate ticket and return to OFFLINE
or sticky QUARANTINED as appropriate. A late positive event does nothing.
PROVEN lease expires; returning to OFFLINE requires revalidation.
After loss, a second attempt is permitted without modelling reboot.
There is no production gate open action in this prototype.

## Invariants (defined BEFORE implementation)

P3-01: No event (CONNECTED/GOT_IP, old or new) can reach PROVEN.
P3-02: Snapshot checks only permit a PROBE, never PROVEN.
P3-03: Probe result requires current epoch and probe serial, response
authenticity, challenge binding and deadline, all checked by owner.
P3-04: Loss/stop/queue overflow revokes; stale result cannot resurrect.
P3-05: Clock rollback, arithmetic overflow or impossible state fails
closed, with sticky QUARANTINED for corruption/critical faults.
P3-06: At most one probe per attempt; proof lease is bounded.
P3-07: Different attempt epochs cannot reuse a ticket.
P3-08: No hardware, NVS, SDK, Telegram, Dahua or production calls.
P3-09: Host test proof flags are simulated assumptions, not TLS proof.
P3-10: Network READY must not automatically imply Dahua or Telegram
healthy; validation is per endpoint, per operation and bounded in time.

## Blocking integration obligations

1. Design a real adapter for fresh authenticated exchange with
   independently verified challenge, TLS and connection ownership.
2. Correlate per-operation I/O tickets and cancel/revoke under FreeRTOS
   scheduling. P2 drain is just a host model, not socket cleanup.
3. Demonstrate the absence of API/event source proof is tolerable
   for the actual FR-01 security requirements; explicitly decide
   whether stale LOST_IP false revocations are acceptable.
4. Verify bounded backoff, retry and eventual reconnect with AP cycling,
   loss of event notifications, AP authentication errors, DHCP failures.
5. Verify no old TCP/TLS/RPC session survives loss; Dahua HTTP remains
   unauthenticated in an attacker-controlled LAN even if Wi-Fi is up.
6. Perform HIL only on a separate test S3 after explicit approval.

No full FR-01 claim until real ESP-IDF integration, network adapter
validation, concurrency safety and hardware AP loss/recovery tests.
