/* NP-08 independent compile-only target. No runtime calls.
 * NEVER FLASH; no network/ESP event loop is activated by app_main. */
void app_main(void) {}
