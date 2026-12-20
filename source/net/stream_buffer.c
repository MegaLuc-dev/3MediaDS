#include "stream_buffer.h"

#include <stdlib.h>
#include <string.h>

bool stream_buffer_init(StreamBuffer* sb, size_t capacity) {
    if (sb == NULL || capacity == 0) {
        return false;
    }
    memset(sb, 0, sizeof(*sb));
    sb->data = (u8*)malloc(capacity);
    if (sb->data == NULL) {
        return false;
    }
    sb->capacity = capacity;
    sb->prebuffering = true;
    LightLock_Init(&sb->lock);
    LightEvent_Init(&sb->data_event, RESET_ONESHOT);
    LightEvent_Init(&sb->space_event, RESET_ONESHOT);
    sb->initialized = true;
    return true;
}

void stream_buffer_free(StreamBuffer* sb) {
    if (sb == NULL) {
        return;
    }
    if (sb->initialized) {
        stream_buffer_set_abort(sb);
    }
    if (sb->data != NULL) {
        free(sb->data);
        sb->data = NULL;
    }
    sb->capacity = 0;
    sb->initialized = false;
}

void stream_buffer_reset(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return;
    }
    LightLock_Lock(&sb->lock);
    sb->read_pos = 0;
    sb->write_pos = 0;
    sb->used = 0;
    sb->eof = false;
    sb->abort = false;
    sb->error = false;
    sb->prebuffering = true;
    LightLock_Unlock(&sb->lock);
    LightEvent_Signal(&sb->space_event);
}

size_t stream_buffer_write(StreamBuffer* sb, const u8* src, size_t len,
                           const volatile bool* cancel) {
    if (sb == NULL || !sb->initialized || src == NULL || len == 0) {
        return 0;
    }

    size_t written = 0;
    while (written < len) {
        if (cancel != NULL && *cancel) {
            return 0;
        }

        LightLock_Lock(&sb->lock);
        if (sb->abort || sb->eof) {
            LightLock_Unlock(&sb->lock);
            return 0;
        }

        size_t free_space = sb->capacity - sb->used;
        if (free_space == 0) {
            LightLock_Unlock(&sb->lock);
            LightEvent_WaitTimeout(&sb->space_event, 20000000LL);
            continue;
        }

        size_t chunk = len - written;
        if (chunk > free_space) {
            chunk = free_space;
        }

        size_t first = sb->capacity - sb->write_pos;
        if (first > chunk) {
            first = chunk;
        }
        memcpy(sb->data + sb->write_pos, src + written, first);
        sb->write_pos = (sb->write_pos + first) % sb->capacity;

        size_t second = chunk - first;
        if (second > 0) {
            memcpy(sb->data + sb->write_pos, src + written + first, second);
            sb->write_pos = (sb->write_pos + second) % sb->capacity;
        }

        sb->used += chunk;
        written += chunk;

        if (sb->prebuffering && sb->used >= STREAM_PREBUFFER_BYTES) {
            sb->prebuffering = false;
        }
        LightLock_Unlock(&sb->lock);
        LightEvent_Signal(&sb->data_event);
    }

    return written;
}

size_t stream_buffer_read(StreamBuffer* sb, u8* dst, size_t len) {
    if (sb == NULL || !sb->initialized || dst == NULL || len == 0) {
        return 0;
    }

    size_t total_read = 0;
    while (total_read < len) {
        LightLock_Lock(&sb->lock);
        if (sb->abort) {
            LightLock_Unlock(&sb->lock);
            return total_read;
        }

        /* Esperar al prebuffer inicial salvo si ya llegó EOF */
        if (sb->prebuffering && !sb->eof && sb->used < STREAM_PREBUFFER_BYTES) {
            LightLock_Unlock(&sb->lock);
            LightEvent_WaitTimeout(&sb->data_event, 20000000LL);
            continue;
        }

        if (sb->used == 0) {
            if (sb->eof || sb->error) {
                LightLock_Unlock(&sb->lock);
                return total_read;
            }
            sb->prebuffering = true;
            LightLock_Unlock(&sb->lock);
            LightEvent_WaitTimeout(&sb->data_event, 20000000LL);
            continue;
        }

        size_t chunk = len - total_read;
        if (chunk > sb->used) {
            chunk = sb->used;
        }

        size_t first = sb->capacity - sb->read_pos;
        if (first > chunk) {
            first = chunk;
        }
        memcpy(dst + total_read, sb->data + sb->read_pos, first);
        sb->read_pos = (sb->read_pos + first) % sb->capacity;

        size_t second = chunk - first;
        if (second > 0) {
            memcpy(dst + total_read + first, sb->data + sb->read_pos, second);
            sb->read_pos = (sb->read_pos + second) % sb->capacity;
        }

        sb->used -= chunk;
        total_read += chunk;
        LightLock_Unlock(&sb->lock);
        LightEvent_Signal(&sb->space_event);
    }

    return total_read;
}

void stream_buffer_set_eof(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return;
    }
    LightLock_Lock(&sb->lock);
    sb->eof = true;
    sb->prebuffering = false;
    LightLock_Unlock(&sb->lock);
    LightEvent_Signal(&sb->data_event);
}

void stream_buffer_set_abort(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return;
    }
    LightLock_Lock(&sb->lock);
    sb->abort = true;
    sb->prebuffering = false;
    LightLock_Unlock(&sb->lock);
    LightEvent_Signal(&sb->data_event);
    LightEvent_Signal(&sb->space_event);
}

void stream_buffer_set_error(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return;
    }
    LightLock_Lock(&sb->lock);
    sb->error = true;
    sb->prebuffering = false;
    LightLock_Unlock(&sb->lock);
    LightEvent_Signal(&sb->data_event);
}

size_t stream_buffer_used(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return 0;
    }
    LightLock_Lock(&sb->lock);
    size_t u = sb->used;
    LightLock_Unlock(&sb->lock);
    return u;
}

bool stream_buffer_is_eof(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return true;
    }
    LightLock_Lock(&sb->lock);
    bool v = sb->eof;
    LightLock_Unlock(&sb->lock);
    return v;
}

bool stream_buffer_is_aborted(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return true;
    }
    LightLock_Lock(&sb->lock);
    bool v = sb->abort;
    LightLock_Unlock(&sb->lock);
    return v;
}

bool stream_buffer_is_buffering(StreamBuffer* sb) {
    if (sb == NULL || !sb->initialized) {
        return false;
    }
    LightLock_Lock(&sb->lock);
    bool v = sb->prebuffering && !sb->eof && !sb->abort && !sb->error;
    LightLock_Unlock(&sb->lock);
    return v;
}
