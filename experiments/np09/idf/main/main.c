#include "sdkconfig.h"
#include "../../hil_probe.h"
#include "../../h03_probe.h"
#include "../../h04_probe.h"
#include "../../h05_probe.h"

/* This image is compile-only by default. Do NOT flash hardware as part
 * of NP09 preparation. Physical testing needs separate explicit approval. */
void app_main(void) {
#if CONFIG_NP09_H05_AUTORUN
    (void)np09_h05_run();
#elif CONFIG_NP09_H04_AUTORUN
    (void)np09_h04_run();
#elif CONFIG_NP09_H03_AUTORUN
    (void)np09_h03_run();
#elif CONFIG_NP09_HIL_AUTORUN
    (void)np09_hil_run();
#else
    /* Intentional inert default: no tasks, event loop or network. */
#endif
}
