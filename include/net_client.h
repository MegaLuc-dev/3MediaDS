#ifndef NET_CLIENT_H
#define NET_CLIENT_H

#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "stream_buffer.h"

#define SOC_BUFFER_ALIGN 0x1000
#define SOC_BUFFER_SIZE  0x100000

typedef struct {
    u8*    data;
    size_t size;
    long   http_code;
} NetResponse;

bool net_client_init(void);
void net_client_shutdown(void);
bool net_client_is_ready(void);

bool net_client_http_get_buffer(const char* url,
                                bool allow_insecure_tls,
                                size_t max_bytes,
                                const volatile bool* cancel,
                                NetResponse* out_resp);

void net_response_free(NetResponse* resp);

bool net_client_http_stream_to_ring(const char* url,
                                    bool allow_insecure_tls,
                                    StreamBuffer* ring,
                                    const volatile bool* cancel,
                                    long* out_http_code);

/* Codifica un segmento para query string (usar free() en el resultado). */
char* net_client_url_escape(const char* str);

#endif /* NET_CLIENT_H */
