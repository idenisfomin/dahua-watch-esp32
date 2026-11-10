#ifndef DG_NP09_H05_PROBE_H
#define DG_NP09_H05_PROBE_H

/* NP09/H05 — real SDK witness: proves producer is inside
 * esp_event_post_to when owner executes STOP and teardown.
 * Lab-only, requires CONFIG_NP09_H05_AUTORUN and
 * CONFIG_NP09_H05_SDK_WITNESS in the local esp_event override.
 * No network, NVS, eFuse, OTA, Dahua or Telegram. */

int np09_h05_run(void);

#endif
