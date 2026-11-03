/*
 * Dahua T-202 diagnostic, macOS ONLY. Deliberate opt-in HTTPS read-only RPC2.
 * No HTTP, redirects, proxies, automatic retries, account mutations or logging
 * credentials/challenge/session/responses. Never called by ESP32 firmware.
 */
#include <arpa/inet.h>
#include <curl/curl.h>
#include <readpassphrase.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "dahua_rpc2_client.h"

#define PROBE_HOST_MAX 127U
#define PROBE_CA_MAX 255U
#define PROBE_REQUEST_MAX 1024U
#define PROBE_CONNECT_MS 3000L
#define PROBE_TOTAL_MS 5000L

typedef struct {
    const char *host;
    const char *ip;
    const char *ca;
    unsigned port;
    bool live;
    bool dry;
} t202_probe_target_t;

static void clear_bytes(void *ptr, size_t size)
{
    if (!ptr) return;
    volatile uint8_t *p = ptr;
    while (size--) *p++ = 0U;
}

static bool valid_host(const char *s)
{
    if (!s) return false;
    const size_t n=strnlen(s, PROBE_HOST_MAX+1U);
    if (n==0U || n>PROBE_HOST_MAX || s[0]=='.' || s[n-1U]=='.')
        return false;
    size_t label_len=0;
    bool label_end_hyphen=false;
    for (size_t i=0U; i<n; ++i) {
        const unsigned char c=(unsigned char)s[i];
        if (c=='.') {
            if (label_len==0U || label_end_hyphen) return false;
            label_len=0;
            label_end_hyphen=false;
            continue;
        }
        if (!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
              (c>='0' && c<='9') || c=='-') ||
            (label_len==0U && c=='-') || ++label_len>63U)
            return false;
        label_end_hyphen=(c=='-');
    }
    return label_len>0U && !label_end_hyphen;
}

static bool private_ipv4(const char *src)
{
    /* inet_pton() can accept noncanonical leading-zero octets on some OSes.
     * Reject all noncanonical representations before interpreting the route. */
    if (!src) return false;
    const char *p=src;
    for (unsigned octet=0;octet<4U;++octet) {
        const char *start=p;
        unsigned value=0U, digits=0U;
        while (*p>='0' && *p<='9') {
            if (++digits>3U) return false;
            value=value*10U+(unsigned)(*p-'0');
            if (value>255U) return false;
            ++p;
        }
        if (digits==0U || (digits>1U && *start=='0')) return false;
        if (octet==3U) {
            if (*p!='\0') return false;
        } else if (*p++!='.') return false;
    }
    struct in_addr a={0};
    if (inet_pton(AF_INET,src,&a)!=1) return false;
    const uint32_t host=ntohl(a.s_addr);
    return ((host & UINT32_C(0xff000000))==UINT32_C(0x0a000000)) ||
           ((host & UINT32_C(0xfff00000))==UINT32_C(0xac100000)) ||
           ((host & UINT32_C(0xffff0000))==UINT32_C(0xc0a80000));
}

static bool parse_port(const char *s, unsigned *out)
{
    if (!s || !*s || !out) return false;
    unsigned val=0U;
    for (const char *p=s; *p; ++p) {
        if (*p<'0' || *p>'9') return false;
        const unsigned digit=(unsigned)(*p-'0');
        if (val>65535U/10U) return false;
        val=val*10U+digit;
        if (val>65535U) return false;
    }
    if (val==0U) return false;
    *out=val;
    return true;
}

static bool parse_options(int argc, char *const argv[],
                          t202_probe_target_t *t)
{
    if (!t) return false;
    memset(t,0,sizeof(*t));
    for (int i=1;i<argc;++i) {
        const char *flag=argv[i];
        if (!strcmp(flag,"--dry-run")) {
            if (t->dry) return false;
            t->dry=true;
        } else if (!strcmp(flag,"--allow-live")) {
            if (t->live) return false;
            t->live=true;
        } else if (!strcmp(flag,"--host") && i+1<argc && !t->host) {
            t->host=argv[++i];
        } else if (!strcmp(flag,"--ip") && i+1<argc && !t->ip) {
            t->ip=argv[++i];
        } else if (!strcmp(flag,"--ca") && i+1<argc && !t->ca) {
            t->ca=argv[++i];
        } else if (!strcmp(flag,"--port") && i+1<argc && !t->port) {
            if (!parse_port(argv[++i],&t->port)) return false;
        } else return false;
    }
    if (t->live==t->dry) return false; /* exactly one mode */
    const unsigned fields=(t->host!=NULL)+(t->ip!=NULL)+
                          (t->ca!=NULL)+(t->port!=0U);
    if (t->dry && fields==0U) return true;
    if (fields!=4U || !valid_host(t->host) || !private_ipv4(t->ip))
        return false;
    const size_t ca_len=strnlen(t->ca,PROBE_CA_MAX+1U);
    return ca_len>0U && ca_len<=PROBE_CA_MAX;
}

typedef struct {
    const t202_probe_target_t *target;
} t202_transport_t;

typedef struct {
    char *bytes;
    size_t capacity;
    size_t used;
} t202_response_t;

static size_t collect_response(char *data, size_t size, size_t nmemb,
                               void *opaque)
{
    t202_response_t *sink=opaque;
    if (size!=0U && nmemb>SIZE_MAX/size) return 0U;
    const size_t bytes=size*nmemb;
    if (!sink || bytes>sink->capacity-sink->used) return 0U;
    memcpy(sink->bytes+sink->used,data,bytes);
    sink->used+=bytes;
    return bytes;
}

static bool https_only_rpc2_send(void *context, bool login_endpoint,
                                const char *request, size_t request_len,
                                char *response, size_t capacity,
                                size_t *response_len)
{
    if (response_len) *response_len=0U;
    const t202_transport_t *session=context;
    if (!session || !session->target || !response || !response_len ||
        capacity==0U || capacity>DAHUA_MAX_RPC_BYTES ||
        !request || request_len==0U || request_len>PROBE_REQUEST_MAX)
        return false;
    const t202_probe_target_t *t=session->target;
    char url[PROBE_HOST_MAX+64U]={0};
    char resolve[PROBE_HOST_MAX+64U]={0};
    const int url_len=snprintf(url,sizeof(url),"https://%s:%u%s",
                               t->host,t->port,
                               login_endpoint?"/RPC2_Login":"/RPC2");
    const int resolve_len=snprintf(resolve,sizeof(resolve),"%s:%u:%s",
                                   t->host,t->port,t->ip);
    if (url_len<=0 || (size_t)url_len>=sizeof(url) ||
        resolve_len<=0 || (size_t)resolve_len>=sizeof(resolve))
        return false;

    CURL *handle=curl_easy_init();
    if (!handle) return false;
    struct curl_slist *resolve_list=NULL, *headers=NULL;
    bool ok=false;
    t202_response_t sink={response,capacity,0U};
    resolve_list=curl_slist_append(resolve_list,resolve);
    headers=curl_slist_append(headers,"Content-Type: application/json");
    if (headers) headers=curl_slist_append(headers,"Expect:");
    if (!resolve_list || !headers) goto cleanup;
    /* Explicit secure defaults. No proxy, DNS rebinding, redirects or HTTP. */
#define OPT(k,v) if (curl_easy_setopt(handle,(k),(v))!=CURLE_OK) goto cleanup
    OPT(CURLOPT_URL,url);
    OPT(CURLOPT_RESOLVE,resolve_list);
    OPT(CURLOPT_HTTPHEADER,headers);
    OPT(CURLOPT_POST,1L);
    OPT(CURLOPT_POSTFIELDS,request);
    OPT(CURLOPT_POSTFIELDSIZE_LARGE,(curl_off_t)request_len);
    OPT(CURLOPT_CONNECTTIMEOUT_MS,PROBE_CONNECT_MS);
    OPT(CURLOPT_TIMEOUT_MS,PROBE_TOTAL_MS);
    OPT(CURLOPT_PROTOCOLS,(long)CURLPROTO_HTTPS);
    OPT(CURLOPT_REDIR_PROTOCOLS,(long)CURLPROTO_HTTPS);
    OPT(CURLOPT_FOLLOWLOCATION,0L);
    OPT(CURLOPT_MAXREDIRS,0L);
    OPT(CURLOPT_PROXY,"");
    OPT(CURLOPT_NOPROXY,"*");
    OPT(CURLOPT_SSL_VERIFYPEER,1L);
    OPT(CURLOPT_SSL_VERIFYHOST,2L);
    OPT(CURLOPT_CAINFO,t->ca);
    OPT(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    OPT(CURLOPT_HTTP_VERSION,(long)CURL_HTTP_VERSION_1_1);
    OPT(CURLOPT_IPRESOLVE,(long)CURL_IPRESOLVE_V4);
    OPT(CURLOPT_NOSIGNAL,1L);
    OPT(CURLOPT_WRITEFUNCTION,collect_response);
    OPT(CURLOPT_WRITEDATA,&sink);
#undef OPT
    const CURLcode rc=curl_easy_perform(handle);
    long status=0L;
    if (rc==CURLE_OK && sink.used>0U &&
        curl_easy_getinfo(handle,CURLINFO_RESPONSE_CODE,&status)==CURLE_OK &&
        status==200L) {
        *response_len=sink.used;
        ok=true;
    }
cleanup:
    if (!ok) clear_bytes(response,sink.used);
    curl_slist_free_all(headers);
    curl_slist_free_all(resolve_list);
    curl_easy_cleanup(handle);
    clear_bytes(url,sizeof(url));
    clear_bytes(resolve,sizeof(resolve));
    return ok;
}

static bool valid_ca_file(const char *path)
{
    struct stat st={0};
    if (!path || stat(path,&st)!=0 || !S_ISREG(st.st_mode) ||
        st.st_size<=0 || st.st_size>1048576) return false;
    FILE *fp=fopen(path,"rb");
    if (!fp) return false;
    char prefix[28]={0};
    const size_t got=fread(prefix,1U,27U,fp);
    fclose(fp);
    return got==27U && memcmp(prefix,"-----BEGIN CERTIFICATE-----",27U)==0;
}

static int run_live(const t202_probe_target_t *t)
{
    if (!isatty(STDIN_FILENO) || !isatty(STDERR_FILENO)) {
        fputs("BLOCKED: interactive local terminal required; no requests sent\n",
              stderr);
        return 2;
    }
    if (!valid_ca_file(t->ca)) {
        fputs("BLOCKED: unreadable or invalid CA PEM; no requests sent\n",
              stderr);
        return 2;
    }
    char user[64]={0};
    char password[128]={0};
    if (!readpassphrase("Read-only Dahua username: ",user,sizeof(user),
                        RPP_REQUIRE_TTY|RPP_ECHO_ON) ||
        !readpassphrase("Dahua password (not echoed): ",password,
                        sizeof(password),RPP_REQUIRE_TTY)) {
        clear_bytes(user,sizeof(user));
        clear_bytes(password,sizeof(password));
        fputs("BLOCKED: credential input unavailable; no requests sent\n",stderr);
        return 2;
    }

    /* readpassphrase() truncates on overflow. Treat full buffers as
     * ambiguous/truncated credentials and NEVER attempt authentication. */
    const size_t un=strnlen(user,sizeof(user));
    const size_t pn=strnlen(password,sizeof(password));
    if (un==0U || un>=sizeof(user)-1U ||
        pn==0U || pn>=sizeof(password)-1U) {
        clear_bytes(user,sizeof(user));
        clear_bytes(password,sizeof(password));
        fputs("BLOCKED: credential length invalid; no requests sent\n",stderr);
        return 2;
    }

    int status=2;
    users_snapshot_t *snapshot=calloc(1U,sizeof(*snapshot));
    if (!snapshot) goto clean_secrets;
    if (curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK) goto clean_snapshot;
    const t202_transport_t transport={t};
    const dahua_rpc2_result_t result=dahua_rpc2_read_users_once(
        https_only_rpc2_send,(void *)&transport,user,password,snapshot);
    /* No users' names, password, session, realm, H1/H2 or raw RPC bodies. */
    if (result==DAHUA_RPC2_UNVERIFIED) {
        printf("T202_READONLY_RPC2_PROTOCOL_COMPLETED; "
               "USER_LIST_COMPLETENESS_NOT_VERIFIED; RECORD_COUNT=%zu\n",
               snapshot->count);
        status=0;
    } else {
        printf("T202_READONLY_RPC2_RESULT=%s; "
               "NO_BASELINE_UPDATE\n",dahua_rpc2_result_name(result));
        status=3;
    }
    curl_global_cleanup();
clean_snapshot:
    clear_bytes(snapshot,sizeof(*snapshot));
    free(snapshot);
clean_secrets:
    clear_bytes(user,sizeof(user));
    clear_bytes(password,sizeof(password));
    return status;
}

int main(int argc, char *argv[])
{
    t202_probe_target_t target={0};
    if (!parse_options(argc,argv,&target)) {
        fputs("BLOCKED: use --dry-run [--host NAME --ip PRIVATE_IPV4 "
              "--port PORT --ca PEM] OR --allow-live with all parameters.\n",
              stderr);
        return 2;
    }
    if (target.dry) {
        puts(target.host
             ? "T202_DRY_RUN_SYNTAX_OK: CA and server NOT verified; no network"
             : "T202_DRY_RUN_NO_ENDPOINT: no network or credential access");
        return 0;
    }
    return run_live(&target);
}
