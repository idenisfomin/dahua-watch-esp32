#pragma once
#include <stdbool.h>

/* Bounded laboratory-only internal heap profile: no flash/network I/O. */
bool memory_profile_run(void);
