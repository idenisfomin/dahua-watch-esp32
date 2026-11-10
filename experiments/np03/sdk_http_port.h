#ifndef DG_NP03_SDK_HTTP_PORT_H
#define DG_NP03_SDK_HTTP_PORT_H

#include "http_worker.h"

/* Compiles with pinned ESP-IDF esp_http_client.h; the very same C file is
 * compiled with a minimal host stub to check actual API call ordering.
 * Not wired into app_main; classifier ALWAYS returns AMBIGUOUS.
 * Caller-supplied context must point to an esp_http_client_config_t.
 * Do not pass working credentials or issue live requests in host tests. */
const np03_http_backend *np03_sdk_http_backend(void);

#endif
