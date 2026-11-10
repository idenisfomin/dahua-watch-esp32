/*
 * T-202 real-Dahua read-only oracle, RPC2 engine + snapshot level.
 * Scenario IDs follow docs/T202_REAL_DAHUA_READONLY_ORACLE.md.
 * All bodies are synthetic; numeric device codes are arbitrary labels.
 */
#include "dahua_rpc2_client.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"

#define PASSWORD "fixture-only-password"
#define CHALLENGE "{\"id\":1,\"result\":false,\"error\":{\"code\":268632079}," \
    "\"params\":{\"encryption\":\"Default\",\"realm\":\"Test Realm 001\"," \
    "\"random\":\"123456789\"},\"session\":123}"
#define AUTH_OK "{\"id\":2,\"result\":true,\"session\":123}"
#define LIST2 "{\"id\":3,\"result\":true,\"params\":{\"users\":[" \
    "{\"Name\":\"admin\",\"Group\":\"admin\"},{\"Name\":\"viewer\",\"Group\":\"user\"}]}}"
#define LOGOUT_OK "{\"id\":4,\"result\":true}"
#define FAIL_TRANSPORT NULL

typedef struct {
    const char *body[5];   /* index = RPC id; NULL = transport failure */
    int calls[5];
    int total;
} mock_t;

static bool mock_send(void *context, bool login_endpoint, const char *req,
                      size_t req_len, char *resp, size_t cap, size_t *resp_len)
{
    mock_t *m = context;
    assert(req_len == strlen(req) && req_len < 1024U);
    assert(strstr(req, PASSWORD) == NULL);           /* I06 */
    cJSON *j = cJSON_ParseWithLengthOpts(req, req_len, NULL, false);
    assert(cJSON_IsObject(j));
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(j, "id");
    const cJSON *method = cJSON_GetObjectItemCaseSensitive(j, "method");
    assert(cJSON_IsNumber(id) && cJSON_IsString(method));
    const int step = id->valueint;
    assert(step >= 1 && step <= 4);
    static const char *const allowed[5] = { NULL, "global.login", "global.login",
        "userManager.getUserInfoAll", "global.logout" };   /* I04 */
    assert(strcmp(method->valuestring, allowed[step]) == 0);
    assert(login_endpoint == (step <= 2));
    cJSON_Delete(j);
    ++m->calls[step];
    ++m->total;
    const char *body = m->body[step];
    if (!body) return false;
    const size_t n = strlen(body);
    assert(n <= cap);
    memcpy(resp, body, n);
    *resp_len = n;
    return true;
}

static users_snapshot_t *run(mock_t *m, dahua_rpc2_result_t want,
                             dahua_rpc2_trace_t *trace)
{
    users_snapshot_t *out = calloc(1, sizeof(*out));
    assert(out);
    const dahua_rpc2_result_t got = dahua_rpc2_read_users_once_traced(
        mock_send, m, "lab_account", PASSWORD, out, trace);
    if (got != want)
        fprintf(stderr, "expected %s got %s\n", dahua_rpc2_result_name(want),
                dahua_rpc2_result_name(got));
    assert(got == want);
    assert(out->validated_complete == 0);                   /* I01 */
    if (got != DAHUA_RPC2_UNVERIFIED)                        /* I02 */
        assert(out->count == 0 && out->users[0].name[0] == '\0');
    for (int i = 1; i <= 4; ++i) assert(m->calls[i] <= 1);  /* I03 */
    return out;
}

static mock_t good(void)
{
    mock_t m = { .body = { NULL, CHALLENGE, AUTH_OK, LIST2, LOGOUT_OK } };
    return m;
}

static char *users_json(int count)
{
    const size_t cap = 64U + (size_t)count * 40U;
    char *s = malloc(cap);
    assert(s);
    size_t n = (size_t)snprintf(s, cap, "{\"id\":3,\"result\":true,\"params\":{\"users\":[");
    for (int i = 0; i < count; ++i)
        n += (size_t)snprintf(s + n, cap - n, "%s{\"Name\":\"user%02d\"}",
                              i ? "," : "", i);
    snprintf(s + n, cap - n, "]}}");
    return s;
}

static void list_case(const char *list, dahua_rpc2_result_t want, int snap,
                      const char *label)
{
    mock_t m = good();
    m.body[3] = list;
    dahua_rpc2_trace_t t;
    free(run(&m, want, &t));
    assert(t.snapshot_result == snap);
    assert(t.logout == DAHUA_RPC2_LOGOUT_CONFIRMED && m.calls[4] == 1);
    assert(t.failed_stage == (want == DAHUA_RPC2_UNVERIFIED
                              ? DAHUA_RPC2_STAGE_NONE : DAHUA_RPC2_STAGE_LIST));
    printf("%s_PASS\n", label);
}

static char *nested(unsigned depth, bool inside_string)
{
    /* Valid list with an unknown field nested to `depth` total levels. */
    char *s = malloc(512);
    assert(s);
    char inner[160] = "";
    const unsigned extra = depth - 2U;   /* root + "X" object => depth 2 base */
    size_t k = 0;
    for (unsigned i = 0; i < extra; ++i) inner[k++] = '[';
    inner[k++] = '1';
    for (unsigned i = 0; i < extra; ++i) inner[k++] = ']';
    inner[k] = '\0';
    snprintf(s, 512, "{\"id\":3,\"result\":true,\"X\":{\"v\":%s%s%s},"
             "\"params\":{\"users\":[{\"Name\":\"admin\"}]}}",
             inside_string ? "\"" : "", inner, inside_string ? "\"" : "");
    return s;
}

int main(void)
{
    dahua_rpc2_trace_t t;

    /* R01 */
    { mock_t m = good(); users_snapshot_t *o = run(&m, DAHUA_RPC2_UNVERIFIED, &t);
      assert(o->count == 2 && m.total == 4);
      assert(t.failed_stage == DAHUA_RPC2_STAGE_NONE && !t.device_error_present);
      assert(t.logout == DAHUA_RPC2_LOGOUT_CONFIRMED && t.snapshot_result == 0);
      free(o); puts("R01_SUCCESS_UNVERIFIED_LOGOUT_CONFIRMED_PASS"); }

    /* R02 / R03: rejected second login, distinct codes surface, no list. */
    { mock_t m = good(); m.body[2] = "{\"id\":2,\"result\":false,\"error\":{\"code\":268632081}}";
      free(run(&m, DAHUA_RPC2_AUTH_REJECTED, &t));
      assert(t.device_error_present && t.device_error_code == 268632081U);
      assert(t.failed_stage == DAHUA_RPC2_STAGE_AUTH && m.calls[3] == 0);
      assert(t.logout == DAHUA_RPC2_LOGOUT_CONFIRMED);
      puts("R02_WRONG_PASSWORD_CODE_VISIBLE_PASS"); }
    { mock_t m = good(); m.body[2] = "{\"id\":2,\"result\":false,\"error\":{\"code\":268632085,\"message\":\"x\"}}";
      free(run(&m, DAHUA_RPC2_AUTH_REJECTED, &t));
      assert(t.device_error_present && t.device_error_code == 268632085U);
      assert(m.calls[2] == 1 && m.calls[3] == 0);
      puts("R03_LOCKED_OR_DENIED_NO_RETRY_PASS"); }
    { mock_t m = good(); m.body[2] = "{\"id\":2,\"result\":false}";
      free(run(&m, DAHUA_RPC2_AUTH_REJECTED, &t));
      assert(!t.device_error_present);
      puts("R02B_REJECT_WITHOUT_CODE_PASS"); }

    /* R04 */
    { mock_t m = good(); m.body[1] = "{\"id\":1,\"result\":false,\"error\":{\"code\":287637505}}";
      free(run(&m, DAHUA_RPC2_CHALLENGE_INVALID, &t));
      assert(t.device_error_present && t.device_error_code == 287637505U);
      assert(t.logout == DAHUA_RPC2_LOGOUT_NOT_ATTEMPTED && m.total == 1);
      assert(t.failed_stage == DAHUA_RPC2_STAGE_CHALLENGE);
      puts("R04_UNEXPECTED_CHALLENGE_CODE_PASS"); }

    /* R05-R12 list contract */
    list_case("{\"id\":3,\"result\":true,\"params\":{\"users\":[]}}",
              DAHUA_RPC2_LIST_INVALID, SNAP_INVALID, "R05_EMPTY_LIST");
    { mock_t m = good();
      m.body[3] = "{\"id\":3,\"result\":false,\"error\":{\"code\":268894210,\"message\":\"Method not found\"}}";
      free(run(&m, DAHUA_RPC2_LIST_INVALID, &t));
      assert(t.snapshot_result == SNAP_REJECTED);
      assert(t.device_error_present && t.device_error_code == 268894210U);
      assert(t.logout == DAHUA_RPC2_LOGOUT_CONFIRMED && m.calls[4] == 1);
      puts("R06_UNSUPPORTED_METHOD_CODE_LOGOUT_PASS"); }
    list_case("{\"id\":3,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\",}]}}",
              DAHUA_RPC2_LIST_INVALID, SNAP_MALFORMED, "R07_BAD_JSON");
    list_case("{\"id\":3,\"result\":true,\"params\":{\"users\":[{\"Name\":\"adm",
              DAHUA_RPC2_LIST_INVALID, SNAP_MALFORMED, "R08_TRUNCATED_JSON");
    list_case("{\"id\":3,\"result\":true,\"params\":{\"users\":[{\"Name\":\"Viewer\"},{\"Name\":\"viewer\"}]}}",
              DAHUA_RPC2_LIST_INVALID, SNAP_DUPLICATE, "R09_DUPLICATES");
    { char *s = users_json(65);
      list_case(s, DAHUA_RPC2_LIST_INVALID, SNAP_TOO_MANY, "R10_65_USERS");
      free(s); }
    { char *s = users_json(64); mock_t m = good(); m.body[3] = s;
      users_snapshot_t *o = run(&m, DAHUA_RPC2_UNVERIFIED, &t);
      assert(o->count == 64 && o->validated_complete == 0);
      free(o); free(s); puts("R11_64_USERS_BOUNDARY_PASS"); }
    { mock_t m = good();
      m.body[3] = "{\"id\":3,\"result\":true,\"params\":{\"total\":5,\"hasMore\":true,"
                  "\"users\":[{\"Name\":\"admin\"}]}}";
      users_snapshot_t *o = run(&m, DAHUA_RPC2_UNVERIFIED, &t);
      assert(o->count == 1 && o->validated_complete == 0);
      free(o); puts("R12_PAGINATION_HINT_NEVER_COMPLETE_PASS"); }

    /* R13 */
    { mock_t m = good(); m.body[3] = FAIL_TRANSPORT;
      free(run(&m, DAHUA_RPC2_TRANSPORT_ERROR, &t));
      assert(t.failed_stage == DAHUA_RPC2_STAGE_LIST && t.snapshot_result == -1);
      assert(t.logout == DAHUA_RPC2_LOGOUT_CONFIRMED);
      puts("R13_LIST_TRANSPORT_LOGOUT_PASS"); }

    /* R14 */
    { mock_t m = good(); m.body[4] = "{\"id\":4,\"result\":false}";
      free(run(&m, DAHUA_RPC2_LOGOUT_FAILED, &t));
      assert(t.failed_stage == DAHUA_RPC2_STAGE_LOGOUT);
      assert(t.logout == DAHUA_RPC2_LOGOUT_UNCONFIRMED);
      mock_t m2 = good(); m2.body[4] = FAIL_TRANSPORT;
      free(run(&m2, DAHUA_RPC2_LOGOUT_FAILED, &t));
      assert(t.logout == DAHUA_RPC2_LOGOUT_UNCONFIRMED);
      puts("R14_LOGOUT_FAILURE_PASS"); }

    /* R15: logout failure is visible even when the list already failed. */
    { mock_t m = good(); m.body[3] = "{\"id\":3,\"result\":true,\"params\":{\"users\":[]}}";
      m.body[4] = FAIL_TRANSPORT;
      free(run(&m, DAHUA_RPC2_LIST_INVALID, &t));
      assert(t.logout == DAHUA_RPC2_LOGOUT_UNCONFIRMED);
      assert(t.failed_stage == DAHUA_RPC2_STAGE_LIST);
      mock_t m2 = good(); m2.body[2] = "{\"id\":2,\"result\":false}";
      m2.body[4] = "{\"id\":4,\"result\":false}";
      free(run(&m2, DAHUA_RPC2_AUTH_REJECTED, &t));
      assert(t.logout == DAHUA_RPC2_LOGOUT_UNCONFIRMED);
      puts("R15_LOGOUT_OUTCOME_NOT_HIDDEN_PASS"); }

    /* R17 */
    { mock_t m = good(); users_snapshot_t o;
      assert(dahua_rpc2_read_users_once_traced(mock_send, &m, "a/b", PASSWORD, &o, &t)
             == DAHUA_RPC2_INVALID_ARGUMENT);
      assert(t.failed_stage == DAHUA_RPC2_STAGE_ARGUMENTS && m.total == 0);
      assert(t.logout == DAHUA_RPC2_LOGOUT_NOT_ATTEMPTED);
      puts("R17_INVALID_ARGUMENTS_PASS"); }

    /* R18 */
    { mock_t m = good(); m.body[4] = "{\"id\":9,\"result\":true}";
      free(run(&m, DAHUA_RPC2_LOGOUT_FAILED, &t));
      mock_t m2 = good(); m2.body[3] = "{\"id\":5,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"}]}}";
      free(run(&m2, DAHUA_RPC2_LIST_INVALID, &t));
      puts("R18_FOREIGN_RPC_ID_PASS"); }

    /* R20-R22 nesting bound before cJSON */
    { char *deep = nested(DAHUA_MAX_JSON_DEPTH + 1U, false);
      list_case(deep, DAHUA_RPC2_LIST_INVALID, SNAP_MALFORMED, "R20_LIST_TOO_DEEP");
      free(deep);
      mock_t m = good();
      m.body[1] = "{\"id\":1,\"result\":false,\"error\":{\"code\":268632079},\"params\":"
                  "{\"encryption\":\"Default\",\"realm\":\"r\",\"random\":\"1\",\"x\":"
                  "[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]},\"session\":123}";
      free(run(&m, DAHUA_RPC2_CHALLENGE_INVALID, &t));
      assert(m.total == 1);
      puts("R20_CHALLENGE_TOO_DEEP_PASS"); }
    { char *edge = nested(DAHUA_MAX_JSON_DEPTH, false);
      list_case(edge, DAHUA_RPC2_UNVERIFIED, SNAP_FORMAT_VALID_UNVERIFIED, "R21_DEPTH_16_ACCEPTED");
      free(edge);
      char *str = nested(DAHUA_MAX_JSON_DEPTH + 10U, true);
      list_case(str, DAHUA_RPC2_UNVERIFIED, SNAP_FORMAT_VALID_UNVERIFIED, "R22_BRACKETS_IN_STRING");
      free(str); }

    puts("T202_ORACLE_RPC2_ALL_PASS");
    return 0;
}
