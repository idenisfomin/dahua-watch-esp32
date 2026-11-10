#pragma once
#include <stdbool.h>
/* Single owner: boot once, then bounded pump. Never call from callbacks.
 * On failed boot no pump; static callback targets remain valid until reboot.
 * Late events remain logged; phase eligibility is not source correlation.
 * No teardown/reinitialization and no transport admission API. */
bool controller_boot(void);
void controller_pump(void);
