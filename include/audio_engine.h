#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include <3ds.h>
#include <stdbool.h>
#include <stdint.h>

#include "library_sd.h"
#include "stream_buffer.h"

#define AUDIO_EQ_BARS     20
#define AUDIO_NUM_BUFS    3
#define AUDIO_BUF_FRAMES  4096

typedef struct {
    bool  playing;
    bool  paused;
    bool  buffering;
    bool  eof_reached;
    bool  muted;
    float elapsed_sec;
    float duration_sec;
    u32   sample_rate;
    float eq_levels[AUDIO_EQ_BARS];
} AudioPlaybackSnapshot;

typedef struct {
    LightLock   lock;
    LightEvent  event;
    Thread      thread;
    bool        initialized;
    bool        dsp_available;
    bool        thread_running;
    char        error_msg[96];

    /* Búferes circulares de hardware asignados EXCLUSIVAMENTE con linearAlloc */
    ndspWaveBuf wave_bufs[AUDIO_NUM_BUFS];
    s16*        pcm_bufs[AUDIO_NUM_BUFS];

    /* Streaming HTTP con ring buffer en heap */
    StreamBuffer  stream_buf;
    Thread        net_thread;
    volatile bool stream_cancel;
    char          stream_url[640];
    AudioFormat   stream_fmt_hint;
    bool          stream_insecure_tls;
    float         stream_known_dur;

    /* Comandos protegidos por lock (productor: hilo principal, consumidor: hilo audio) */
    bool        quit;
    bool        cmd_load;
    bool        cmd_load_stream;
    bool        cmd_stop;
    bool        cmd_seek;
    char        pending_path[320];
    float       pending_seek_delta;
    bool        req_paused;
    bool        req_muted;

    /* Telemetría publicada por el hilo de audio (protegida por lock) */
    bool        pub_playing;
    bool        pub_paused;
    bool        pub_buffering;
    bool        pub_eof;
    bool        pub_muted;
    float       pub_elapsed_sec;
    float       pub_duration_sec;
    u32         pub_sample_rate;
    float       pub_eq_levels[AUDIO_EQ_BARS];
} AudioEngine;

bool audio_engine_init(AudioEngine* engine);
void audio_engine_shutdown(AudioEngine* engine);

bool audio_engine_is_available(const AudioEngine* engine);
const char* audio_engine_error(const AudioEngine* engine);

bool audio_engine_play_file(AudioEngine* engine, const char* path);
bool audio_engine_play_stream(AudioEngine* engine,
                              const char* url,
                              AudioFormat fmt_hint,
                              bool allow_insecure_tls,
                              float known_duration_sec);
void audio_engine_toggle_pause(AudioEngine* engine);
void audio_engine_set_paused(AudioEngine* engine, bool paused);
void audio_engine_stop(AudioEngine* engine);
void audio_engine_seek_relative(AudioEngine* engine, float delta_sec);
void audio_engine_set_mute(AudioEngine* engine, bool muted);

void audio_engine_poll_state(AudioEngine* engine, AudioPlaybackSnapshot* out);

/* Enrutamiento nativo de parlantes con tapa cerrada mediante cdc:CHK */
void audio_engine_remember_output_route(void);
void audio_engine_route_for_lid(bool lid_closed);
void audio_engine_restore_output_route(void);

#endif /* AUDIO_ENGINE_H */
