#include "dahua_rpc2_client.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "dahua_default_auth.h"

#define RPC2_REQUEST_CAP 1024U
#define RPC2_RESPONSE_CAP DAHUA_MAX_RPC_BYTES
#define RPC2_CHALLENGE_CODE 268632079

typedef struct {
    bool numeric;
    double number;
    char text[64];
} rpc_session_t;

static void wipe(void *p, size_t size)
{
    volatile unsigned char *v = (volatile unsigned char *)p;
    while (size--) *v++ = 0U;
}

const char *dahua_rpc2_result_name(dahua_rpc2_result_t r)
{
    switch (r) {
    case DAHUA_RPC2_UNVERIFIED: return "unverified_completeness";
    case DAHUA_RPC2_INVALID_ARGUMENT: return "invalid_argument";
    case DAHUA_RPC2_TRANSPORT_ERROR: return "transport_error";
    case DAHUA_RPC2_CHALLENGE_INVALID: return "challenge_invalid";
    case DAHUA_RPC2_AUTH_REJECTED: return "auth_rejected";
    case DAHUA_RPC2_LIST_INVALID: return "user_list_invalid";
    case DAHUA_RPC2_LOGOUT_FAILED: return "logout_failed";
    case DAHUA_RPC2_MEMORY_ERROR: return "memory_error";
    default: return "unknown";
    }
}

const char *dahua_rpc2_stage_name(dahua_rpc2_stage_t s)
{
    switch (s) {
    case DAHUA_RPC2_STAGE_NONE: return "none";
    case DAHUA_RPC2_STAGE_ARGUMENTS: return "arguments";
    case DAHUA_RPC2_STAGE_CHALLENGE: return "challenge";
    case DAHUA_RPC2_STAGE_AUTH: return "auth";
    case DAHUA_RPC2_STAGE_LIST: return "list";
    case DAHUA_RPC2_STAGE_LOGOUT: return "logout";
    default: return "unknown";
    }
}

const char *dahua_rpc2_logout_name(dahua_rpc2_logout_t l)
{
    switch (l) {
    case DAHUA_RPC2_LOGOUT_NOT_ATTEMPTED: return "not_attempted";
    case DAHUA_RPC2_LOGOUT_CONFIRMED: return "confirmed";
    case DAHUA_RPC2_LOGOUT_UNCONFIRMED: return "unconfirmed";
    default: return "unknown";
    }
}

static bool unique_key(const cJSON *obj, const char *key)
{
    if (!cJSON_IsObject(obj)) return false;
    unsigned count = 0U;
    for (const cJSON *p = obj->child; p != NULL; p = p->next) {
        if (p->string && strcmp(p->string, key) == 0) ++count;
    }
    return count == 1U;
}

static bool no_embedded_nul(const char *buf, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        if (buf[i] == '\0') return false;
        if (i + 5U < len && buf[i] == '\\' && buf[i + 1U] == 'u' &&
            buf[i + 2U] == '0' && buf[i + 3U] == '0' &&
            buf[i + 4U] == '0' && buf[i + 5U] == '0') return false;
    }
    return true;
}

static void delete_sensitive_json(cJSON *root);

static cJSON *parse_reply(const char *buf, size_t len, int expected_id)
{
    if (!buf || !len || len > RPC2_RESPONSE_CAP ||
        !no_embedded_nul(buf, len) ||
        !dahua_json_depth_ok(buf, len, DAHUA_MAX_JSON_DEPTH)) return NULL;
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(buf, len, &end, false);
    if (!root) return NULL;
    bool valid = cJSON_IsObject(root) && end && end <= buf + len &&
                 unique_key(root, "id") && unique_key(root, "result");
    if (valid) {
        for (const char *p = end; p < buf + len; ++p) {
            if (*p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') valid = false;
        }
    }
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(root, "id");
    const cJSON *result = cJSON_GetObjectItemCaseSensitive(root, "result");
    valid = valid && cJSON_IsNumber(id) &&
            id->valuedouble == (double)expected_id && cJSON_IsBool(result);
    if (!valid) { delete_sensitive_json(root); return NULL; }
    return root;
}

static bool bounded_field(const cJSON *obj, const char *key, char *dest,
                          size_t capacity)
{
    if (!unique_key(obj, key)) return false;
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsString(v) || !v->valuestring) return false;
    const size_t n = strnlen(v->valuestring, capacity);
    if (!n || n >= capacity) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)v->valuestring[i];
        if (c < 0x20U || c > 0x7eU) return false;
    }
    memcpy(dest, v->valuestring, n + 1U);
    return true;
}

/*
 * cJSON parser owns these copied strings. Wipe before freeing to avoid
 * leaving challenge/session material in reusable heap allocations.
 * This must only be called on parsed, owned trees (not string references).
 */
static void wipe_json_values(cJSON *node)
{
    for (cJSON *p=node; p; p=p->next) {
        if (p->child) wipe_json_values(p->child);
        if (p->valuestring) {
            volatile unsigned char *v=(volatile unsigned char *)p->valuestring;
            for (size_t i=0,n=strlen(p->valuestring); i<n; ++i) v[i]=0U;
        }
    }
}
static void delete_sensitive_json(cJSON *root)
{
    if (!root) return;
    wipe_json_values(root);
    cJSON_Delete(root);
}

/* Record only the numeric error.code of the first rejected reply. */
static void note_device_error(const cJSON *root, dahua_rpc2_trace_t *t)
{
    if (!t || t->device_error_present || !unique_key(root, "error")) return;
    const cJSON *error = cJSON_GetObjectItemCaseSensitive(root, "error");
    if (!unique_key(error, "code")) return;
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(error, "code");
    if (!cJSON_IsNumber(code)) return;
    const double v = code->valuedouble;
    if (v < 0.0 || v > 4294967295.0 || v != (double)(uint64_t)v) return;
    t->device_error_present = true;
    t->device_error_code = (uint32_t)v;
}

static bool parse_session_value(const cJSON *v, rpc_session_t *out)
{
    if (cJSON_IsNumber(v)) {
        const double number = v->valuedouble;
        /* All integers in this range are exact in cJSON double. */
        if (number < 1.0 || number > 4294967295.0 ||
            number != (double)(uint64_t)number) return false;
        out->numeric = true;
        out->number = number;
        return true;
    }
    if (!cJSON_IsString(v) || !v->valuestring) return false;
    const size_t n = strnlen(v->valuestring, sizeof(out->text));
    if (n == 0U || n >= sizeof(out->text)) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)v->valuestring[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    out->numeric = false;
    memcpy(out->text, v->valuestring, n + 1U);
    return true;
}

static bool reply_session(const cJSON *root, rpc_session_t *session,
                          bool required)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, "session");
    if (!v && !required) return true;
    if (!unique_key(root, "session") || !v) return false;
    rpc_session_t next = { 0 };
    if (!parse_session_value(v, &next)) return false;
    *session = next;
    return true;
}

static bool safe_user(const char *user)
{
    if (!user) return false;
    const size_t n = strnlen(user, 64U);
    if (!n || n >= 64U) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = user[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return false;
    }
    return true;
}

/*
 * Serialize fixed, audited RPC methods without cJSON heap copies of H2.
 * Session values are already restricted to numbers or safe ASCII strings.
 */
static bool make_request(char *dest, size_t cap, int id, const char *method,
                         const char *user, const char *pass,
                         const rpc_session_t *session, bool second_login)
{
    char field[100] = { 0 };
    if (session) {
        const int n = session->numeric
            ? snprintf(field, sizeof(field), ",\"session\":%.0f", session->number)
            : snprintf(field, sizeof(field), ",\"session\":\"%s\"", session->text);
        if (n < 0 || (size_t)n >= sizeof(field)) return false;
    }
    int n = -1;
    if (strcmp(method, "global.login") == 0) {
        if (!safe_user(user) || !pass) return false;
        if (second_login) {
            if (!session || strlen(pass) != 32U) return false;
            for (size_t i = 0; i < 32U; ++i)
                if (!((pass[i] >= '0' && pass[i] <= '9') ||
                      (pass[i] >= 'A' && pass[i] <= 'F'))) return false;
        } else if (session || pass[0] != '\0') {
            return false;
        }
        n = snprintf(dest, cap,
            "{\"method\":\"global.login\",\"params\":"
            "{\"userName\":\"%s\",\"password\":\"%s\","
            "\"clientType\":\"Dahua3.0-Web3.0\"%s},\"id\":%d%s}",
            user, pass,
            second_login ? ",\"authorityType\":\"Default\","
                           "\"passwordType\":\"Default\"" : "",
            id, field);
    } else if (strcmp(method, "userManager.getUserInfoAll") == 0 ||
               strcmp(method, "global.logout") == 0) {
        if (!session || user || pass) return false;
        n = snprintf(dest, cap, "{\"method\":\"%s\","
                     "\"params\":{},\"id\":%d%s}",
                     method, id, field);
    }
    return n > 0 && (size_t)n < cap;
}

static bool send_request(dahua_rpc2_send_fn send, void *ctx,
                         bool login_endpoint, char *request,
                         char *reply, size_t *reply_len)
{
    const size_t n = strlen(request);
    *reply_len = 0U;
    const bool ok = send(ctx, login_endpoint, request, n, reply,
                         RPC2_RESPONSE_CAP, reply_len);
    wipe(request, RPC2_REQUEST_CAP);
    return ok && *reply_len > 0U && *reply_len <= RPC2_RESPONSE_CAP;
}

dahua_rpc2_result_t dahua_rpc2_read_users_once(
    dahua_rpc2_send_fn send, void *ctx, const char *username,
    const char *password, users_snapshot_t *output)
{
    return dahua_rpc2_read_users_once_traced(send, ctx, username, password,
                                             output, NULL);
}

dahua_rpc2_result_t dahua_rpc2_read_users_once_traced(
    dahua_rpc2_send_fn send, void *ctx, const char *username,
    const char *password, users_snapshot_t *output,
    dahua_rpc2_trace_t *trace)
{
    dahua_rpc2_trace_t local_trace;
    dahua_rpc2_trace_t *t = trace ? trace : &local_trace;
    memset(t, 0, sizeof(*t));
    t->snapshot_result = -1;
    t->failed_stage = DAHUA_RPC2_STAGE_ARGUMENTS;
    if (!output) return DAHUA_RPC2_INVALID_ARGUMENT;
    memset(output, 0, sizeof(*output));
    if (!send || !safe_user(username) || !password ||
        strnlen(password, 128U) == 0U ||
        strnlen(password, 128U) > 127U) return DAHUA_RPC2_INVALID_ARGUMENT;

    /* Heap, not app_main stack: 16KiB response + bounded request. */
    char *response = calloc(RPC2_RESPONSE_CAP + 1U, 1U);
    char *request = calloc(RPC2_REQUEST_CAP, 1U);
    if (!response || !request) {
        free(response); free(request);
        return DAHUA_RPC2_MEMORY_ERROR;
    }
    dahua_rpc2_stage_t stage = DAHUA_RPC2_STAGE_CHALLENGE;
    dahua_rpc2_result_t status = DAHUA_RPC2_CHALLENGE_INVALID;
    rpc_session_t session = { 0 };
    bool session_seen = false;
    cJSON *root = NULL;
    char realm[128] = { 0 };
    char random[128] = { 0 };
    char proof[DAHUA_DEFAULT_PROOF_HEX_SIZE] = { 0 };
    size_t n = 0U;

    if (!make_request(request, RPC2_REQUEST_CAP, 1, "global.login",
                      username, "", NULL, false) ||
        !send_request(send, ctx, true, request, response, &n)) {
        status = DAHUA_RPC2_TRANSPORT_ERROR;
        goto cleanup;
    }
    root = parse_reply(response, n, 1);
    if (!root) goto cleanup;
    const cJSON *result = cJSON_GetObjectItemCaseSensitive(root, "result");
    const cJSON *error = cJSON_GetObjectItemCaseSensitive(root, "error");
    const cJSON *params = cJSON_GetObjectItemCaseSensitive(root, "params");
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(error, "code");
    const cJSON *encryption = cJSON_GetObjectItemCaseSensitive(params, "encryption");
    if (cJSON_IsTrue(result) || !unique_key(root, "error") ||
        !unique_key(root, "params") || !unique_key(error, "code") ||
        !cJSON_IsNumber(code) || code->valuedouble != RPC2_CHALLENGE_CODE ||
        !unique_key(params, "encryption") || !cJSON_IsString(encryption) ||
        !encryption->valuestring || strcmp(encryption->valuestring, "Default") != 0 ||
        !bounded_field(params, "realm", realm, sizeof(realm)) ||
        !bounded_field(params, "random", random, sizeof(random)) ||
        !reply_session(root, &session, true)) {
        if (!(cJSON_IsNumber(code) && code->valuedouble == RPC2_CHALLENGE_CODE))
            note_device_error(root, t);
        goto cleanup;
    }
    session_seen = true;
    delete_sensitive_json(root); root = NULL;
    wipe(response, RPC2_RESPONSE_CAP + 1U);
    stage = DAHUA_RPC2_STAGE_AUTH;
    if (!dahua_default_md5_proof(username, realm, random, password, proof)) goto cleanup;
    wipe(realm, sizeof(realm)); wipe(random, sizeof(random));

    if (!make_request(request, RPC2_REQUEST_CAP, 2, "global.login",
                      username, proof, &session, true)) {
        status = DAHUA_RPC2_MEMORY_ERROR;
        goto cleanup;
    }
    wipe(proof, sizeof(proof));
    if (!send_request(send, ctx, true, request, response, &n)) {
        status = DAHUA_RPC2_TRANSPORT_ERROR;
        goto cleanup;
    }
    root = parse_reply(response, n, 2);
    status = DAHUA_RPC2_AUTH_REJECTED;
    if (!root) goto cleanup;
    result = cJSON_GetObjectItemCaseSensitive(root, "result");
    if (!cJSON_IsTrue(result) || !reply_session(root, &session, false)) {
        note_device_error(root, t);
        status = DAHUA_RPC2_AUTH_REJECTED;
        goto cleanup;
    }
    delete_sensitive_json(root); root = NULL;
    wipe(response, RPC2_RESPONSE_CAP + 1U);
    stage = DAHUA_RPC2_STAGE_LIST;

    if (!make_request(request, RPC2_REQUEST_CAP, 3,
                      "userManager.getUserInfoAll", NULL, NULL, &session, false)) {
        status = DAHUA_RPC2_MEMORY_ERROR;
        goto cleanup;
    }
    if (!send_request(send, ctx, false, request, response, &n)) {
        status = DAHUA_RPC2_TRANSPORT_ERROR;
        goto cleanup;
    }
    const snapshot_result_t snap = dahua_snapshot_parse(response, n, 3, output);
    t->snapshot_result = (int)snap;
    if (snap == SNAP_REJECTED) {
        root = parse_reply(response, n, 3);
        note_device_error(root, t);
        delete_sensitive_json(root); root = NULL;
    }
    status = (snap == SNAP_FORMAT_VALID_UNVERIFIED)
                ? DAHUA_RPC2_UNVERIFIED : DAHUA_RPC2_LIST_INVALID;

cleanup:
    delete_sensitive_json(root);
    /* Attempt to end our own session if a challenge returned an ID.
       Logout may fail after partial authorization; local state still clears.
       The logout outcome is always reported in the trace, never hidden. */
    if (session_seen) {
        bool logged_out = false;
        wipe(response, RPC2_RESPONSE_CAP + 1U);
        if (make_request(request, RPC2_REQUEST_CAP, 4,
                         "global.logout", NULL, NULL, &session, false) &&
            send_request(send, ctx, false, request, response, &n)) {
            cJSON *out = parse_reply(response, n, 4);
            logged_out = out &&
                cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(out, "result"));
            delete_sensitive_json(out);
        }
        t->logout = logged_out ? DAHUA_RPC2_LOGOUT_CONFIRMED
                               : DAHUA_RPC2_LOGOUT_UNCONFIRMED;
        if (!logged_out && status == DAHUA_RPC2_UNVERIFIED) {
            status = DAHUA_RPC2_LOGOUT_FAILED;
            stage = DAHUA_RPC2_STAGE_LOGOUT;
        }
    }
    wipe(proof, sizeof(proof));
    wipe(realm, sizeof(realm));
    wipe(random, sizeof(random));
    wipe(&session, sizeof(session));
    wipe(response, RPC2_RESPONSE_CAP + 1U);
    wipe(request, RPC2_REQUEST_CAP);
    free(response);
    free(request);
    t->failed_stage = (status == DAHUA_RPC2_UNVERIFIED)
                          ? DAHUA_RPC2_STAGE_NONE : stage;
    if (status != DAHUA_RPC2_UNVERIFIED) memset(output, 0, sizeof(*output));
    return status;
}
