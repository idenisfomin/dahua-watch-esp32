#ifndef DG_NP07_SDK_EVENT_RELEASE_H
#define DG_NP07_SDK_EVENT_RELEASE_H

#include "release_proof.h"
#include "esp_event.h"

/* Compile-tested only. This wrapper does not register a handler, create
 * a loop, or certify in-flight dispatch. Do not invoke against live tasks
 * before a reviewed registration/lifetime ownership design exists. */
np07_status np07_sdk_unregister(np07_release *ledger, tp_ticket ticket,
                                esp_event_base_t base, int32_t event_id,
                                esp_event_handler_instance_t instance);

/* Deliberately non-authorizing platform probe (no real drain witness). */
np06_probe_result np07_sdk_callback_barrier(void *context,tp_ticket ticket);

#endif
