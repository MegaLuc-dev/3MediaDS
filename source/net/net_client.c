#include "net_client.h"

#include <sys/select.h>
#include <curl/curl.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

static u32* s_soc_buffer = NULL;
static bool s_soc_ready = false;
static bool s_curl_ready = false;

typedef struct {
    u8*                  data;
    size_t               size;
    size_t               capacity;
    size_t               max_bytes;
    const volatile bool* cancel;
    bool                 oom;
} MemWriteCtx;

typedef struct {
    StreamBuffer*        ring;
    const volatile bool* cancel;
} RingWriteCtx;

static int curl_abort_progress(void* clientp,
                               curl_off_t dltotal, curl_off_t dlnow,
                               curl_off_t ultotal, curl_off_t ulnow) {
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    const volatile bool* cancel = (const volatile bool*)clientp;
    if (cancel != NULL && *cancel) {
        return 1;
    }
    return 0;
}

typedef struct {
    StreamBuffer*        ring;
    const volatile bool* cancel;
} RingProgressCtx;

static int curl_ring_progress(void* clientp,
                              curl_off_t dltotal, curl_off_t dlnow,
                              curl_off_t ultotal, curl_off_t ulnow) {
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    RingProgressCtx* ctx = (RingProgressCtx*)clientp;
    if (ctx == NULL) {
        return 0;
    }
    if ((ctx->cancel != NULL && *ctx->cancel) || stream_buffer_is_aborted(ctx->ring)) {
        return 1;
    }
    return 0;
}

static size_t mem_write_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    MemWriteCtx* ctx = (MemWriteCtx*)userdata;
    if (ctx == NULL) {
        return 0;
    }
    if (ctx->cancel != NULL && *ctx->cancel) {
        return 0;
    }

    size_t incoming = size * nmemb;
    if (incoming == 0) {
        return 0;
    }
    if (ctx->size + incoming > ctx->max_bytes) {
        return 0;
    }

    if (ctx->size + incoming + 1 > ctx->capacity) {
        size_t new_cap = (ctx->capacity == 0) ? 16384u : ctx->capacity;
        while (new_cap < ctx->size + incoming + 1) {
            new_cap *= 2u;
        }
        if (new_cap > ctx->max_bytes + 1) {
            new_cap = ctx->max_bytes + 1;
        }
        u8* next = (u8*)realloc(ctx->data, new_cap);
        if (next == NULL) {
            ctx->oom = true;
            return 0;
        }
        ctx->data = next;
        ctx->capacity = new_cap;
    }

    memcpy(ctx->data + ctx->size, ptr, incoming);
    ctx->size += incoming;
    ctx->data[ctx->size] = '\0';
    return incoming;
}

static size_t ring_write_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    RingWriteCtx* ctx = (RingWriteCtx*)userdata;
    if (ctx == NULL || ctx->ring == NULL) {
        return 0;
    }
    size_t incoming = size * nmemb;
    if (incoming == 0) {
        return 0;
    }
    if (ctx->cancel != NULL && *ctx->cancel) {
        return 0;
    }
    size_t written = stream_buffer_write(ctx->ring, (const u8*)ptr, incoming, ctx->cancel);
    return written;
}

static void configure_common_curl(CURL* curl, const char* url, bool allow_insecure_tls) {
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "3MediaDS/0.3");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

    if (allow_insecure_tls) {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    } else {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    }
}

bool net_client_init(void) {
    if (s_soc_ready && s_curl_ready) {
        return true;
    }

    if (s_soc_buffer == NULL) {
        s_soc_buffer = (u32*)memalign(SOC_BUFFER_ALIGN, SOC_BUFFER_SIZE);
        if (s_soc_buffer == NULL) {
            return false;
        }
    }

    if (!s_soc_ready) {
        Result rc = socInit(s_soc_buffer, SOC_BUFFER_SIZE);
        if (R_FAILED(rc)) {
            free(s_soc_buffer);
            s_soc_buffer = NULL;
            return false;
        }
        s_soc_ready = true;
    }

    if (!s_curl_ready) {
        if (curl_global_init(CURL_GLOBAL_ALL) != CURLE_OK) {
            socExit();
            s_soc_ready = false;
            free(s_soc_buffer);
            s_soc_buffer = NULL;
            return false;
        }
        s_curl_ready = true;
    }

    return true;
}

void net_client_shutdown(void) {
    if (s_curl_ready) {
        curl_global_cleanup();
        s_curl_ready = false;
    }
    if (s_soc_ready) {
        socExit();
        s_soc_ready = false;
    }
    if (s_soc_buffer != NULL) {
        free(s_soc_buffer);
        s_soc_buffer = NULL;
    }
}

bool net_client_is_ready(void) {
    return (s_soc_ready && s_curl_ready);
}

void net_response_free(NetResponse* resp) {
    if (resp == NULL) {
        return;
    }
    if (resp->data != NULL) {
        free(resp->data);
        resp->data = NULL;
    }
    resp->size = 0;
    resp->http_code = 0;
}

bool net_client_http_get_buffer(const char* url,
                                bool allow_insecure_tls,
                                size_t max_bytes,
                                const volatile bool* cancel,
                                NetResponse* out_resp) {
    if (out_resp == NULL) {
        return false;
    }
    memset(out_resp, 0, sizeof(*out_resp));

    if (!net_client_is_ready() || url == NULL || url[0] == '\0' || max_bytes == 0) {
        return false;
    }

    CURL* curl = curl_easy_init();
    if (curl == NULL) {
        return false;
    }

    MemWriteCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.max_bytes = max_bytes;
    ctx.cancel = cancel;

    configure_common_curl(curl, url, allow_insecure_tls);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, mem_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curl_abort_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, (void*)cancel);

    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || ctx.oom || (cancel != NULL && *cancel)) {
        free(ctx.data);
        return false;
    }

    out_resp->data = ctx.data;
    out_resp->size = ctx.size;
    out_resp->http_code = code;
    return (code >= 200 && code < 300);
}

bool net_client_http_stream_to_ring(const char* url,
                                    bool allow_insecure_tls,
                                    StreamBuffer* ring,
                                    const volatile bool* cancel,
                                    long* out_http_code) {
    if (out_http_code != NULL) {
        *out_http_code = 0;
    }
    if (!net_client_is_ready() || url == NULL || url[0] == '\0' || ring == NULL) {
        return false;
    }

    CURL* curl = curl_easy_init();
    if (curl == NULL) {
        return false;
    }

    RingWriteCtx wctx = { .ring = ring, .cancel = cancel };
    RingProgressCtx pctx = { .ring = ring, .cancel = cancel };

    configure_common_curl(curl, url, allow_insecure_tls);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 0L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 15L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, ring_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &wctx);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curl_ring_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &pctx);

    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);

    if (out_http_code != NULL) {
        *out_http_code = code;
    }

    return (res == CURLE_OK && code >= 200 && code < 300);
}

char* net_client_url_escape(const char* str) {
    if (str == NULL) {
        return NULL;
    }
    CURL* curl = curl_easy_init();
    if (curl == NULL) {
        return NULL;
    }
    char* esc = curl_easy_escape(curl, str, 0);
    char* copy = NULL;
    if (esc != NULL) {
        size_t len = strlen(esc);
        copy = (char*)malloc(len + 1);
        if (copy != NULL) {
            memcpy(copy, esc, len + 1);
        }
        curl_free(esc);
    }
    curl_easy_cleanup(curl);
    return copy;
}
