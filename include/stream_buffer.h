#ifndef STREAM_BUFFER_H
#define STREAM_BUFFER_H

#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STREAM_BUFFER_CAPACITY (1536u * 1024u) /* 1.5 MB */
#define STREAM_PREBUFFER_BYTES (128u * 1024u)  /* 128 KB antes de arrancar */

typedef struct {
    LightLock  lock;
    LightEvent data_event;
    LightEvent space_event;
    u8*        data;
    size_t     capacity;
    size_t     read_pos;
    size_t     write_pos;
    size_t     used;
    bool       eof;
    bool       abort;
    bool       error;
    bool       prebuffering;
    bool       initialized;
} StreamBuffer;

bool stream_buffer_init(StreamBuffer* sb, size_t capacity);
void stream_buffer_free(StreamBuffer* sb);

void stream_buffer_reset(StreamBuffer* sb);
size_t stream_buffer_write(StreamBuffer* sb, const u8* src, size_t len,
                           const volatile bool* cancel);
size_t stream_buffer_read(StreamBuffer* sb, u8* dst, size_t len);

void stream_buffer_set_eof(StreamBuffer* sb);
void stream_buffer_set_abort(StreamBuffer* sb);
void stream_buffer_set_error(StreamBuffer* sb);

size_t stream_buffer_used(StreamBuffer* sb);
bool stream_buffer_is_eof(StreamBuffer* sb);
bool stream_buffer_is_aborted(StreamBuffer* sb);
bool stream_buffer_is_buffering(StreamBuffer* sb);

#endif /* STREAM_BUFFER_H */
