/*
 * Oracle R16 / I08: every cJSON heap block freed by the snapshot parser and
 * by the RPC2 engine must no longer contain account-data values, including
 * fields the parser ignores (e.g. a password hash some firmware may return).
 */
#include "dahua_rpc2_client.h"
#include "dahua_snapshot.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"

static const char *const MARKS[] = { "HASHMARKER7f3a", "MEMOMARKER19c2", "viewerZQ" };
static unsigned leaked;
static unsigned blocks;

typedef union { size_t n; max_align_t align; } hdr_t;

static bool contains(const unsigned char *p, size_t n, const char *m)
{
    const size_t k = strlen(m);
    for (size_t i = 0; i + k <= n; ++i)
        if (memcmp(p + i, m, k) == 0) return true;
    return false;
}

static void *hook_malloc(size_t n)
{
    hdr_t *h = malloc(sizeof(hdr_t) + n);
    if (!h) return NULL;
    h->n = n;
    return h + 1;
}

static void hook_free(void *ptr)
{
    if (!ptr) return;
    hdr_t *h = (hdr_t *)ptr - 1;
    ++blocks;
    for (size_t i = 0; i < sizeof(MARKS) / sizeof(MARKS[0]); ++i)
        if (contains(ptr, h->n, MARKS[i])) ++leaked;
    free(h);
}

static const char LIST[] =
    "{\"id\":3,\"result\":true,\"params\":{\"users\":["
    "{\"Name\":\"admin\",\"Group\":\"admin\",\"Password\":\"HASHMARKER7f3a\","
    "\"Memo\":\"MEMOMARKER19c2\",\"AuthorityList\":[\"Monitor\",\"MEMOMARKER19c2\"]},"
    "{\"Name\":\"viewerZQ\",\"Group\":\"user\"}]}}";

/* RPC2 path: the same list delivered through the engine. */
static bool send_fixture(void *ctx, bool login, const char *req, size_t req_len,
                         char *resp, size_t cap, size_t *resp_len)
{
    (void)ctx; (void)login; (void)req_len;
    const char *body;
    if (strstr(req, "\"id\":1")) body = "{\"id\":1,\"result\":false,\"error\":{\"code\":268632079},"
        "\"params\":{\"encryption\":\"Default\",\"realm\":\"Test Realm 001\",\"random\":\"123456789\"},\"session\":123}";
    else if (strstr(req, "\"id\":2")) body = "{\"id\":2,\"result\":true}";
    else if (strstr(req, "\"id\":3")) body = LIST;
    else body = "{\"id\":4,\"result\":true}";
    const size_t n = strlen(body);
    assert(n <= cap);
    memcpy(resp, body, n);
    *resp_len = n;
    return true;
}

int main(void)
{
    cJSON_Hooks hooks = { hook_malloc, hook_free };
    cJSON_InitHooks(&hooks);

    users_snapshot_t *out = calloc(1, sizeof(*out));
    assert(out);
    assert(dahua_snapshot_parse(LIST, strlen(LIST), 3, out) == SNAP_FORMAT_VALID_UNVERIFIED);
    assert(out->count == 2 && blocks > 0U);
    if (leaked) fprintf(stderr, "snapshot: %u freed blocks still held account data\n", leaked);
    assert(leaked == 0U);
    puts("R16_SNAPSHOT_FREED_BLOCKS_WIPED_PASS");

    /* Failure path also wipes (duplicate after a hash-bearing entry). */
    static const char DUP[] =
        "{\"id\":3,\"result\":true,\"params\":{\"users\":["
        "{\"Name\":\"admin\",\"Password\":\"HASHMARKER7f3a\"},{\"Name\":\"ADMIN\"}]}}";
    leaked = blocks = 0U;
    assert(dahua_snapshot_parse(DUP, strlen(DUP), 3, out) == SNAP_DUPLICATE);
    assert(blocks > 0U && leaked == 0U);
    puts("R16_SNAPSHOT_FAILURE_PATH_WIPED_PASS");

    leaked = blocks = 0U;
    dahua_rpc2_trace_t t;
    assert(dahua_rpc2_read_users_once_traced(send_fixture, NULL, "lab_account",
           "fixture-only-password", out, &t) == DAHUA_RPC2_UNVERIFIED);
    assert(blocks > 0U && leaked == 0U && out->count == 2);
    puts("R16_RPC2_ENGINE_FREED_BLOCKS_WIPED_PASS");
    free(out);
    puts("T202_SNAPSHOT_WIPE_ALL_PASS");
    return 0;
}
