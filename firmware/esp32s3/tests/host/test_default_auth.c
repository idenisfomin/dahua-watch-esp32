#include "dahua_default_auth.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/*
 * Independently computed via Python 3 hashlib.md5:
 * username=lab_account, realm="Test Realm 001", random=123456789,
 * password="fixture-only-password" (non-secret test data).
 * H1=8C1B3A19E1E78BA87F48129350480418
 * H2=83A1640489FCAF5F9A9AF91B75CF4ED8
 */
int main(void)
{
    char out[DAHUA_DEFAULT_PROOF_HEX_SIZE];
    assert(dahua_default_md5_proof("lab_account", "Test Realm 001",
           "123456789", "fixture-only-password", out));
    assert(strcmp(out, "83A1640489FCAF5F9A9AF91B75CF4ED8") == 0);
    puts("HOST_DAHUA_MD5_VECTOR_PASS");

    assert(dahua_default_md5_proof("lab_account", "Test Realm 001",
           "123456789", "fixture-only-password", out));
    assert(strcmp(out, "83A1640489FCAF5F9A9AF91B75CF4ED8") == 0);
    puts("HOST_DAHUA_MD5_DETERMINISTIC_PASS");

    memset(out, 'X', sizeof(out));
    assert(!dahua_default_md5_proof("", "Realm", "Random", "Password", out));
    for (size_t i = 0; i < sizeof(out); ++i) assert(out[i] == 0);
    puts("HOST_DAHUA_MD5_EMPTY_USER_DENIED");

    memset(out, 'X', sizeof(out));
    assert(!dahua_default_md5_proof("admin", "", "Random", "Password", out));
    assert(out[0] == '\0');
    puts("HOST_DAHUA_MD5_EMPTY_REALM_DENIED");

    memset(out, 'X', sizeof(out));
    assert(!dahua_default_md5_proof("admin", "Realm", "", "Password", out));
    assert(out[0] == '\0');
    puts("HOST_DAHUA_MD5_EMPTY_RANDOM_DENIED");

    memset(out, 'X', sizeof(out));
    assert(!dahua_default_md5_proof("admin", "Realm", "Random", "", out));
    assert(out[0] == '\0');
    puts("HOST_DAHUA_MD5_EMPTY_PASSWORD_DENIED");

    char too_long[256];
    memset(too_long, 'a', sizeof(too_long));
    too_long[sizeof(too_long) - 1U] = '\0';
    memset(out, 'X', sizeof(out));
    assert(!dahua_default_md5_proof("admin", "Realm", too_long,
                                   "Password", out));
    assert(out[0] == '\0');
    puts("HOST_DAHUA_MD5_LENGTH_DENIED");

    assert(!dahua_default_md5_proof("admin", "Realm", "Random",
                                   "Password", NULL));
    puts("HOST_DAHUA_MD5_NULL_OUTPUT_DENIED");

    puts("DAHUA_DEFAULT_AUTH_HOST_TESTS_PASS");
}
