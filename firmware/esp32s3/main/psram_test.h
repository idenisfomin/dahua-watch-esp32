#pragma once

#include <stdbool.h>

/* Diagnostic-only, bounded, no networking or persistent writes. */
bool psram_run_pattern_test(void);
