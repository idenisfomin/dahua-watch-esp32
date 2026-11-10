#pragma once

#include <stdbool.h>
#include <stddef.h>

#define DAHUA_DEFAULT_PROOF_HEX_SIZE 33U

/*
 * Compatibility helper for Dahua "Default" RPC2 login only.
 * H1 = MD5(user:realm:password), H2 = MD5(user:random:UPPERCASE(H1)).
 * output = UPPERCASE hex H2.
 *
 * This MD5 protocol does NOT provide network authentication or encryption.
 * No HTTP requests or persistent secret storage are performed by this module.
 *
 * False means invalid input or unavailable digest; output is always cleared.
 * Password/realm/random must be NUL-terminated; callers enforce input limits
 * before passing untrusted JSON to this helper.
 */
bool dahua_default_md5_proof(const char *username, const char *realm,
                             const char *random, const char *password,
                             char output[DAHUA_DEFAULT_PROOF_HEX_SIZE]);
