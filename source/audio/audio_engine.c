#include "audio_engine.h"
#include "library_sd.h"
#include "net_client.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dr_flac.h"
#include "dr_mp3.h"
#include "dr_wav.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define AUDIO_CHANNEL     0
#define AUDIO_THREAD_PRIO 0x28
#define AUDIO_THREAD_STK  (64 * 1024)
#define EQ_WINDOW_SIZE    256
#define PI_F              3.14159265358979f

/* ============================================================================
 * Abstracción común AudioDecoder (FLAC, MP3, WAV, OGG Vorbis)
 * Siempre entrega PCM16 estéreo intercalado.
 * ============================================================================ */

typedef struct {
    AudioFormat format;
    bool        open;
    bool        is_stream;
    u32         sample_rate;
    u32         channels;
    u64         total_frames;
    u64         current_frame;

    drflac*     flac;
    drmp3       mp3;
    drwav       wav;
    stb_vorbis* ogg;

    /* Scratch para convertir mono / multicanal -> estéreo sin malloc por bloque */
    s16         scratch[AUDIO_BUF_FRAMES * 2];
} AudioDecoder;

static void decoder_close(AudioDecoder* dec) {
    if (!dec->open) {
        return;
    }
    switch (dec->format) {
        case AUDIO_FMT_FLAC:
            if (dec->flac != NULL) {
                drflac_close(dec->flac);
                dec->flac = NULL;
            }
            break;
        case AUDIO_FMT_MP3:
            drmp3_uninit(&dec->mp3);
            break;
        case AUDIO_FMT_WAV:
            drwav_uninit(&dec->wav);
            break;
        case AUDIO_FMT_OGG:
            if (dec->ogg != NULL) {
                stb_vorbis_close(dec->ogg);
                dec->ogg = NULL;
            }
            break;
        default:
            break;
    }
    dec->open = false;
    dec->is_stream = false;
    dec->format = AUDIO_FMT_UNKNOWN;
    dec->sample_rate = 0;
    dec->channels = 0;
    dec->total_frames = 0;
    dec->current_frame = 0;
}

static size_t stream_flac_read_cb(void* pUserData, void* pBufferOut, size_t bytesToRead) {
    return stream_buffer_read((StreamBuffer*)pUserData, (u8*)pBufferOut, bytesToRead);
}

static drflac_bool32 stream_flac_seek_cb(void* pUserData, int offset, drflac_seek_origin origin) {
    (void)pUserData;
    (void)offset;
    (void)origin;
    return DRFLAC_FALSE;
}

static size_t stream_mp3_read_cb(void* pUserData, void* pBufferOut, size_t bytesToRead) {
    return stream_buffer_read((StreamBuffer*)pUserData, (u8*)pBufferOut, bytesToRead);
}

static drmp3_bool32 stream_mp3_seek_cb(void* pUserData, int offset, drmp3_seek_origin origin) {
    (void)pUserData;
    (void)offset;
    (void)origin;
    return DRMP3_FALSE;
}

static bool decoder_open_stream(AudioDecoder* dec, StreamBuffer* sb,
                                AudioFormat fmt_hint, float known_duration_sec) {
    decoder_close(dec);
    if (sb == NULL) {
        return false;
    }

    if (fmt_hint == AUDIO_FMT_FLAC) {
        dec->flac = drflac_open(stream_flac_read_cb, stream_flac_seek_cb, NULL, sb, NULL);
        if (dec->flac == NULL || dec->flac->sampleRate == 0 || dec->flac->channels == 0) {
            if (dec->flac != NULL) {
                drflac_close(dec->flac);
                dec->flac = NULL;
            }
            return false;
        }
        dec->format = AUDIO_FMT_FLAC;
        dec->is_stream = true;
        dec->sample_rate = dec->flac->sampleRate;
        dec->channels = dec->flac->channels;
        dec->total_frames = (known_duration_sec > 0.0f)
                                ? (u64)(known_duration_sec * (float)dec->sample_rate)
                                : dec->flac->totalPCMFrameCount;
        dec->current_frame = 0;
        dec->open = true;
        return true;
    }

    /* Streaming MP3 (transcodificado o nativo) */
    if (!drmp3_init(&dec->mp3, stream_mp3_read_cb, stream_mp3_seek_cb, NULL, NULL, sb, NULL)) {
        return false;
    }
    if (dec->mp3.sampleRate == 0 || dec->mp3.channels == 0) {
        drmp3_uninit(&dec->mp3);
        return false;
    }
    dec->format = AUDIO_FMT_MP3;
    dec->is_stream = true;
    dec->sample_rate = dec->mp3.sampleRate;
    dec->channels = dec->mp3.channels;
    dec->total_frames = (known_duration_sec > 0.0f)
                            ? (u64)(known_duration_sec * (float)dec->sample_rate)
                            : 0;
    dec->current_frame = 0;
    dec->open = true;
    return true;
}

static u64 estimate_mp3_frames(const char* path, u32 sample_rate) {
    if (sample_rate == 0) {
        return 0;
    }
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    long fsize = 0;
    if (fseek(f, 0, SEEK_END) == 0) {
        fsize = ftell(f);
        rewind(f);
    }
    long start = 0;
    u8 hdr[10];
    if (fread(hdr, 1, 10, f) == 10 && memcmp(hdr, "ID3", 3) == 0) {
        u32 tag_sz = ((u32)(hdr[6] & 0x7Fu) << 21) |
                     ((u32)(hdr[7] & 0x7Fu) << 14) |
                     ((u32)(hdr[8] & 0x7Fu) << 7) |
                     (u32)(hdr[9] & 0x7Fu);
        start = 10L + (long)tag_sz;
    }
    u16 br_kbps = 192;
    if (start < fsize && fseek(f, start, SEEK_SET) == 0) {
        u8 probe[4096];
        size_t got = fread(probe, 1, sizeof(probe), f);
        static const u16 br_v1l3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
        for (size_t i = 0; i + 3 < got; i++) {
            if (probe[i] == 0xFF && (probe[i + 1] & 0xE0u) == 0xE0u) {
                u8 bi = (probe[i + 2] >> 4) & 0x0Fu;
                if (bi > 0 && bi < 15) {
                    br_kbps = br_v1l3[bi];
                    break;
                }
            }
        }
    }
    fclose(f);
    if (fsize <= start || br_kbps == 0) {
        return 0;
    }
    double secs = (double)(fsize - start) * 8.0 / ((double)br_kbps * 1000.0);
    return (u64)(secs * (double)sample_rate);
}

static bool decoder_open(AudioDecoder* dec, const char* path) {
    decoder_close(dec);
    if (path == NULL || path[0] == '\0') {
        return false;
    }

    AudioFormat fmt = library_detect_format(path);
    if (fmt == AUDIO_FMT_FLAC) {
        dec->flac = drflac_open_file(path, NULL);
        if (dec->flac == NULL || dec->flac->sampleRate == 0 || dec->flac->channels == 0) {
            if (dec->flac != NULL) {
                drflac_close(dec->flac);
                dec->flac = NULL;
            }
            return false;
        }
        dec->format = fmt;
        dec->sample_rate = dec->flac->sampleRate;
        dec->channels = dec->flac->channels;
        dec->total_frames = dec->flac->totalPCMFrameCount;
        dec->current_frame = 0;
        dec->open = true;
        return true;
    }

    if (fmt == AUDIO_FMT_MP3) {
        if (!drmp3_init_file(&dec->mp3, path, NULL)) {
            return false;
        }
        if (dec->mp3.sampleRate == 0 || dec->mp3.channels == 0) {
            drmp3_uninit(&dec->mp3);
            return false;
        }
        dec->format = fmt;
        dec->sample_rate = dec->mp3.sampleRate;
        dec->channels = dec->mp3.channels;
        dec->total_frames = estimate_mp3_frames(path, dec->sample_rate);
        dec->current_frame = 0;
        dec->open = true;
        return true;
    }

    if (fmt == AUDIO_FMT_WAV) {
        if (!drwav_init_file(&dec->wav, path, NULL)) {
            return false;
        }
        if (dec->wav.sampleRate == 0 || dec->wav.channels == 0) {
            drwav_uninit(&dec->wav);
            return false;
        }
        dec->format = fmt;
        dec->sample_rate = dec->wav.sampleRate;
        dec->channels = dec->wav.channels;
        dec->total_frames = dec->wav.totalPCMFrameCount;
        dec->current_frame = 0;
        dec->open = true;
        return true;
    }

    if (fmt == AUDIO_FMT_OGG) {
        int err = 0;
        dec->ogg = stb_vorbis_open_filename(path, &err, NULL);
        if (dec->ogg == NULL) {
            return false;
        }
        stb_vorbis_info info = stb_vorbis_get_info(dec->ogg);
        if (info.sample_rate == 0 || info.channels == 0) {
            stb_vorbis_close(dec->ogg);
            dec->ogg = NULL;
            return false;
        }
        dec->format = fmt;
        dec->sample_rate = (u32)info.sample_rate;
        dec->channels = (u32)info.channels;
        dec->total_frames = (u64)stb_vorbis_stream_length_in_samples(dec->ogg);
        dec->current_frame = 0;
        dec->open = true;
        return true;
    }

    return false;
}

static size_t read_raw_s16_frames(AudioDecoder* dec, size_t max_frames, s16* dst) {
    switch (dec->format) {
        case AUDIO_FMT_FLAC:
            return (size_t)drflac_read_pcm_frames_s16(dec->flac, max_frames, dst);
        case AUDIO_FMT_MP3:
            return (size_t)drmp3_read_pcm_frames_s16(&dec->mp3, max_frames, dst);
        case AUDIO_FMT_WAV:
            return (size_t)drwav_read_pcm_frames_s16(&dec->wav, max_frames, dst);
        default:
            return 0;
    }
}

static size_t decoder_read_pcm16_stereo(AudioDecoder* dec, s16* out_stereo, size_t max_frames) {
    if (!dec->open || max_frames == 0) {
        return 0;
    }

    if (dec->format == AUDIO_FMT_OGG) {
        int got = stb_vorbis_get_samples_short_interleaved(
            dec->ogg, 2, out_stereo, (int)(max_frames * 2));
        if (got > 0) {
            dec->current_frame += (u64)got;
            return (size_t)got;
        }
        return 0;
    }

    if (dec->channels == 2) {
        size_t got = read_raw_s16_frames(dec, max_frames, out_stereo);
        dec->current_frame += (u64)got;
        return got;
    }

    if (dec->channels == 1) {
        size_t got = read_raw_s16_frames(dec, max_frames, dec->scratch);
        for (size_t i = 0; i < got; i++) {
            s16 s = dec->scratch[i];
            out_stereo[i * 2] = s;
            out_stereo[i * 2 + 1] = s;
        }
        dec->current_frame += (u64)got;
        return got;
    }

    /* Multicanal (>2): downmix simple de L/R leyendo de a bloques seguros */
    const size_t ch = dec->channels;
    const size_t chunk_cap = (sizeof(dec->scratch) / sizeof(s16)) / ch;
    size_t total = 0;
    while (total < max_frames && chunk_cap > 0) {
        size_t want = max_frames - total;
        if (want > chunk_cap) {
            want = chunk_cap;
        }
        size_t got = read_raw_s16_frames(dec, want, dec->scratch);
        if (got == 0) {
            break;
        }
        for (size_t i = 0; i < got; i++) {
            out_stereo[(total + i) * 2]     = dec->scratch[i * ch];
            out_stereo[(total + i) * 2 + 1] = dec->scratch[i * ch + 1];
        }
        total += got;
        if (got < want) {
            break;
        }
    }
    dec->current_frame += (u64)total;
    return total;
}

static bool decoder_seek_frame(AudioDecoder* dec, u64 target_frame) {
    if (!dec->open) {
        return false;
    }
    if (dec->total_frames > 0 && target_frame >= dec->total_frames) {
        target_frame = (dec->total_frames > 1) ? (dec->total_frames - 1) : 0;
    }

    bool ok = false;
    switch (dec->format) {
        case AUDIO_FMT_FLAC:
            ok = drflac_seek_to_pcm_frame(dec->flac, target_frame) != 0;
            break;
        case AUDIO_FMT_MP3:
            ok = drmp3_seek_to_pcm_frame(&dec->mp3, target_frame) != 0;
            break;
        case AUDIO_FMT_WAV:
            ok = drwav_seek_to_pcm_frame(&dec->wav, target_frame) != 0;
            break;
        case AUDIO_FMT_OGG:
            ok = stb_vorbis_seek_frame(dec->ogg, (unsigned int)target_frame) != 0;
            break;
        default:
            break;
    }
    if (ok) {
        dec->current_frame = target_frame;
    }
    return ok;
}

/* ============================================================================
 * Visualizador real de 20 bandas mediante Goertzel con ventana de Hann
 * ============================================================================ */

static float s_hann[EQ_WINDOW_SIZE];
static bool  s_hann_ready = false;

static void ensure_hann_window(void) {
    if (s_hann_ready) {
        return;
    }
    for (int i = 0; i < EQ_WINDOW_SIZE; i++) {
        s_hann[i] = 0.5f * (1.0f - cosf((2.0f * PI_F * (float)i) / (float)(EQ_WINDOW_SIZE - 1)));
    }
    s_hann_ready = true;
}

static void compute_eq_bands(const s16* pcm_stereo, size_t frames, u32 sample_rate,
                             float out_bands[AUDIO_EQ_BARS]) {
    ensure_hann_window();

    if (frames < 16 || sample_rate == 0) {
        memset(out_bands, 0, sizeof(float) * AUDIO_EQ_BARS);
        return;
    }

    float mono[EQ_WINDOW_SIZE];
    const size_t n = (frames < EQ_WINDOW_SIZE) ? frames : EQ_WINDOW_SIZE;
    const size_t stride = (frames >= EQ_WINDOW_SIZE) ? (frames / EQ_WINDOW_SIZE) : 1;

    float rms_acc = 0.0f;
    for (size_t i = 0; i < n; i++) {
        size_t idx = i * stride;
        if (idx >= frames) {
            idx = frames - 1;
        }
        float l = (float)pcm_stereo[idx * 2] / 32768.0f;
        float r = (float)pcm_stereo[idx * 2 + 1] / 32768.0f;
        float m = 0.5f * (l + r);
        mono[i] = m * s_hann[i];
        rms_acc += m * m;
    }
    for (size_t i = n; i < EQ_WINDOW_SIZE; i++) {
        mono[i] = 0.0f;
    }

    float rms = sqrtf(rms_acc / (float)n);
    const float f_min = 60.0f;
    float f_max = 14000.0f;
    if (f_max > (float)sample_rate * 0.45f) {
        f_max = (float)sample_rate * 0.45f;
    }
    const float ratio = powf(f_max / f_min, 1.0f / (float)(AUDIO_EQ_BARS - 1));
    const float eff_sr = (float)sample_rate / (float)stride;

    for (int b = 0; b < AUDIO_EQ_BARS; b++) {
        float freq = f_min * powf(ratio, (float)b);
        float norm_f = freq / eff_sr;
        if (norm_f > 0.48f) {
            norm_f = 0.48f;
        }
        float omega = 2.0f * PI_F * norm_f;
        float coeff = 2.0f * cosf(omega);
        float q0 = 0.0f;
        float q1 = 0.0f;
        float q2 = 0.0f;

        for (int i = 0; i < EQ_WINDOW_SIZE; i++) {
            q0 = coeff * q1 - q2 + mono[i];
            q2 = q1;
            q1 = q0;
        }

        float power = q1 * q1 + q2 * q2 - q1 * q2 * coeff;
        if (power < 0.0f) {
            power = 0.0f;
        }
        float mag = sqrtf(power) / (float)(EQ_WINDOW_SIZE * 0.25f);
        /* Mezcla ligera con RMS para mantener energía suave en frecuencias bajas/medias */
        float tilt = 1.0f + (float)b * 0.08f;
        float level = sqrtf(mag * tilt * 1.45f + rms * 0.35f);
        if (level > 1.0f) {
            level = 1.0f;
        } else if (level < 0.0f) {
            level = 0.0f;
        }
        out_bands[b] = level;
    }
}

/* ============================================================================
 * Callback NDSP y hilo de decodificación
 * ============================================================================ */

static void audio_ndsp_callback(void* userdata) {
    AudioEngine* engine = (AudioEngine*)userdata;
    if (engine != NULL) {
        LightEvent_Signal(&engine->event);
    }
}

static void apply_channel_mix(bool muted) {
    float mix[12] = {0};
    if (!muted) {
        mix[0] = 1.0f;
        mix[1] = 1.0f;
    }
    ndspChnSetMix(AUDIO_CHANNEL, mix);
}

static void reset_wavebufs(AudioEngine* engine) {
    ndspChnReset(AUDIO_CHANNEL);
    ndspChnInitParams(AUDIO_CHANNEL);
    ndspChnSetInterp(AUDIO_CHANNEL, NDSP_INTERP_LINEAR);
    ndspChnSetFormat(AUDIO_CHANNEL, NDSP_FORMAT_STEREO_PCM16);
    for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
        memset(&engine->wave_bufs[i], 0, sizeof(ndspWaveBuf));
        engine->wave_bufs[i].data_vaddr = engine->pcm_bufs[i];
        engine->wave_bufs[i].status = NDSP_WBUF_FREE;
    }
}

static bool has_active_wavebuf(const AudioEngine* engine) {
    for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
        u8 st = engine->wave_bufs[i].status;
        if (st == NDSP_WBUF_QUEUED || st == NDSP_WBUF_PLAYING) {
            return true;
        }
    }
    return false;
}

static void stream_net_thread_main(void* arg) {
    AudioEngine* engine = (AudioEngine*)arg;
    long http_code = 0;
    bool ok = net_client_http_stream_to_ring(engine->stream_url,
                                             engine->stream_insecure_tls,
                                             &engine->stream_buf,
                                             &engine->stream_cancel,
                                             &http_code);
    if (ok) {
        stream_buffer_set_eof(&engine->stream_buf);
    } else if (!engine->stream_cancel) {
        stream_buffer_set_error(&engine->stream_buf);
    }
    LightEvent_Signal(&engine->event);
}

static void stop_stream_download(AudioEngine* engine) {
    if (engine->net_thread != NULL) {
        engine->stream_cancel = true;
        stream_buffer_set_abort(&engine->stream_buf);
        threadJoin(engine->net_thread, UINT64_MAX);
        threadFree(engine->net_thread);
        engine->net_thread = NULL;
    }
    engine->stream_cancel = false;
}

static void audio_thread_main(void* arg) {
    AudioEngine* engine = (AudioEngine*)arg;
    AudioDecoder* dec = (AudioDecoder*)calloc(1, sizeof(AudioDecoder));
    if (dec == NULL) {
        LightLock_Lock(&engine->lock);
        engine->thread_running = false;
        LightLock_Unlock(&engine->lock);
        return;
    }

    bool local_playing   = false;
    bool local_paused    = false;
    bool local_buffering = false;
    bool local_muted     = false;
    bool local_eof       = false;
    bool eof_signaled    = false;
    u64  frames_played   = 0;
    float local_eq[AUDIO_EQ_BARS] = {0};

    while (true) {
        bool do_quit = false;
        bool do_stop = false;
        bool do_load = false;
        bool do_load_stream = false;
        bool do_seek = false;
        bool want_paused = false;
        bool want_muted = false;
        float seek_delta = 0.0f;
        char load_path[320] = {0};

        LightLock_Lock(&engine->lock);
        do_quit = engine->quit;
        do_stop = engine->cmd_stop;
        do_load = engine->cmd_load;
        do_load_stream = engine->cmd_load_stream;
        do_seek = engine->cmd_seek;
        want_paused = engine->req_paused;
        want_muted  = engine->req_muted;
        seek_delta  = engine->pending_seek_delta;
        if (do_load) {
            snprintf(load_path, sizeof(load_path), "%s", engine->pending_path);
            engine->cmd_load = false;
        }
        engine->cmd_load_stream = false;
        engine->cmd_stop = false;
        engine->cmd_seek = false;
        engine->pending_seek_delta = 0.0f;
        LightLock_Unlock(&engine->lock);

        if (do_quit) {
            break;
        }

        if (do_stop) {
            decoder_close(dec);
            stop_stream_download(engine);
            reset_wavebufs(engine);
            local_playing = false;
            local_paused = false;
            local_buffering = false;
            local_eof = false;
            eof_signaled = false;
            frames_played = 0;
            memset(local_eq, 0, sizeof(local_eq));
        }

        if (do_load) {
            decoder_close(dec);
            stop_stream_download(engine);
            reset_wavebufs(engine);
            memset(local_eq, 0, sizeof(local_eq));
            frames_played = 0;
            local_buffering = false;
            local_eof = false;
            eof_signaled = false;

            if (decoder_open(dec, load_path)) {
                ndspChnSetRate(AUDIO_CHANNEL, (float)dec->sample_rate);
                apply_channel_mix(want_muted);
                local_muted = want_muted;
                local_paused = want_paused;
                ndspChnSetPaused(AUDIO_CHANNEL, local_paused);
                local_playing = true;
            } else {
                local_playing = false;
                local_paused = false;
                local_eof = true;
                eof_signaled = true;
            }
        }

        if (do_load_stream) {
            decoder_close(dec);
            stop_stream_download(engine);
            reset_wavebufs(engine);
            memset(local_eq, 0, sizeof(local_eq));
            frames_played = 0;
            local_eof = false;
            eof_signaled = false;
            local_buffering = true;

            LightLock_Lock(&engine->lock);
            engine->pub_buffering = true;
            engine->pub_playing = true;
            engine->pub_paused = want_paused;
            LightLock_Unlock(&engine->lock);

            stream_buffer_reset(&engine->stream_buf);
            engine->stream_cancel = false;

            s32 cur_prio = AUDIO_THREAD_PRIO;
            svcGetThreadPriority(&cur_prio, CUR_THREAD_HANDLE);
            s32 net_prio = cur_prio + 1;
            if (net_prio > 0x3F) {
                net_prio = 0x3F;
            }

            engine->net_thread = threadCreate(stream_net_thread_main, engine,
                                              32 * 1024, net_prio, -2, false);
            if (engine->net_thread != NULL &&
                decoder_open_stream(dec, &engine->stream_buf,
                                    engine->stream_fmt_hint,
                                    engine->stream_known_dur)) {
                ndspChnSetRate(AUDIO_CHANNEL, (float)dec->sample_rate);
                apply_channel_mix(want_muted);
                local_muted = want_muted;
                local_paused = want_paused;
                ndspChnSetPaused(AUDIO_CHANNEL, local_paused);
                local_playing = true;
                local_buffering = stream_buffer_is_buffering(&engine->stream_buf);
            } else {
                stop_stream_download(engine);
                local_playing = false;
                local_paused = false;
                local_buffering = false;
                local_eof = true;
                eof_signaled = true;
            }
        }

        if (do_seek && dec->open && !dec->is_stream && dec->sample_rate > 0) {
            float cur_sec = (float)dec->current_frame / (float)dec->sample_rate;
            float target_sec = cur_sec + seek_delta;
            if (target_sec < 0.0f) {
                target_sec = 0.0f;
            }
            if (dec->total_frames > 0) {
                float dur = (float)dec->total_frames / (float)dec->sample_rate;
                if (target_sec > dur) {
                    target_sec = dur;
                }
            }
            u64 target_frame = (u64)(target_sec * (float)dec->sample_rate);
            reset_wavebufs(engine);
            ndspChnSetRate(AUDIO_CHANNEL, (float)dec->sample_rate);
            apply_channel_mix(local_muted);
            ndspChnSetPaused(AUDIO_CHANNEL, local_paused);
            if (decoder_seek_frame(dec, target_frame)) {
                frames_played = dec->current_frame;
                local_eof = false;
                eof_signaled = false;
                local_playing = true;
            }
        }

        if (local_muted != want_muted) {
            local_muted = want_muted;
            apply_channel_mix(local_muted);
        }

        if (dec->open && local_paused != want_paused) {
            local_paused = want_paused;
            ndspChnSetPaused(AUDIO_CHANNEL, local_paused);
        }

        /* Rellenar búferes circulares libres con PCM recién decodificado */
        bool submitted_any = false;
        if (dec->open && local_playing && !local_paused && !local_eof) {
            for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
                ndspWaveBuf* wb = &engine->wave_bufs[i];
                if (wb->status == NDSP_WBUF_FREE || wb->status == NDSP_WBUF_DONE) {
                    size_t got = decoder_read_pcm16_stereo(dec, engine->pcm_bufs[i], AUDIO_BUF_FRAMES);
                    if (got > 0) {
                        if (!local_muted) {
                            compute_eq_bands(engine->pcm_bufs[i], got, dec->sample_rate, local_eq);
                        } else {
                            memset(local_eq, 0, sizeof(local_eq));
                        }
                        DSP_FlushDataCache(engine->pcm_bufs[i], (u32)(got * 2 * sizeof(s16)));
                        memset(wb, 0, sizeof(*wb));
                        wb->data_vaddr = engine->pcm_bufs[i];
                        wb->nsamples = (u32)got;
                        ndspChnWaveBufAdd(AUDIO_CHANNEL, wb);
                        frames_played = dec->current_frame;
                        submitted_any = true;
                    } else {
                        local_eof = true;
                        break;
                    }
                }
            }
        }

        /* Detectar fin real de reproducción cuando todos los búferes hayan sonado */
        bool eof_just_finished = false;
        if (local_eof && !eof_signaled && !has_active_wavebuf(engine)) {
            eof_signaled = true;
            eof_just_finished = true;
            local_playing = false;
            memset(local_eq, 0, sizeof(local_eq));
        }

        if (dec->is_stream && dec->open) {
            local_buffering = stream_buffer_is_buffering(&engine->stream_buf);
        } else {
            local_buffering = false;
        }

        if (local_paused || !local_playing) {
            memset(local_eq, 0, sizeof(local_eq));
        }

        /* Publicar telemetría bajo lock */
        LightLock_Lock(&engine->lock);
        engine->pub_playing   = local_playing;
        engine->pub_paused    = local_paused;
        engine->pub_buffering = local_buffering;
        engine->pub_muted     = local_muted;
        if (eof_just_finished) {
            engine->pub_eof = true;
        }
        if (dec->open && dec->sample_rate > 0) {
            engine->pub_sample_rate = dec->sample_rate;
            engine->pub_elapsed_sec = (float)frames_played / (float)dec->sample_rate;
            engine->pub_duration_sec = (dec->total_frames > 0)
                                           ? ((float)dec->total_frames / (float)dec->sample_rate)
                                           : 0.0f;
        } else {
            engine->pub_sample_rate = 0;
            engine->pub_elapsed_sec = 0.0f;
            engine->pub_duration_sec = 0.0f;
        }
        memcpy(engine->pub_eq_levels, local_eq, sizeof(local_eq));
        LightLock_Unlock(&engine->lock);

        if (!submitted_any) {
            LightEvent_WaitTimeout(&engine->event, 20000000LL); /* 20 ms */
        }
    }

    decoder_close(dec);
    stop_stream_download(engine);
    free(dec);

    LightLock_Lock(&engine->lock);
    engine->thread_running = false;
    LightLock_Unlock(&engine->lock);
}

/* ============================================================================
 * API pública
 * ============================================================================ */

bool audio_engine_init(AudioEngine* engine) {
    if (engine == NULL) {
        return false;
    }
    memset(engine, 0, sizeof(*engine));
    LightLock_Init(&engine->lock);
    LightEvent_Init(&engine->event, RESET_ONESHOT);

    if (!stream_buffer_init(&engine->stream_buf, STREAM_BUFFER_CAPACITY)) {
        engine->dsp_available = false;
        snprintf(engine->error_msg, sizeof(engine->error_msg),
                 "%s", "Sin memoria para ring buffer de streaming");
        return false;
    }

    Result rc = ndspInit();
    if (R_FAILED(rc)) {
        stream_buffer_free(&engine->stream_buf);
        engine->dsp_available = false;
        snprintf(engine->error_msg, sizeof(engine->error_msg),
                 "%s", "DSP no disponible: genera dspfirm.cdc con Rosalina");
        return false;
    }

    const size_t buf_bytes = (size_t)AUDIO_BUF_FRAMES * 2u * sizeof(s16);
    for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
        engine->pcm_bufs[i] = (s16*)linearAlloc(buf_bytes);
        if (engine->pcm_bufs[i] == NULL) {
            for (int j = 0; j < i; j++) {
                linearFree(engine->pcm_bufs[j]);
                engine->pcm_bufs[j] = NULL;
            }
            ndspExit();
            engine->dsp_available = false;
            snprintf(engine->error_msg, sizeof(engine->error_msg),
                     "%s", "Sin memoria lineal para búferes NDSP");
            return false;
        }
        memset(engine->pcm_bufs[i], 0, buf_bytes);
    }

    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    reset_wavebufs(engine);
    apply_channel_mix(false);
    ndspSetCallback(audio_ndsp_callback, engine);

    s32 main_prio = AUDIO_THREAD_PRIO;
    svcGetThreadPriority(&main_prio, CUR_THREAD_HANDLE);
    s32 worker_prio = main_prio - 1;
    if (worker_prio < 0x18) {
        worker_prio = 0x18;
    }

    engine->thread_running = true;
    engine->thread = threadCreate(audio_thread_main, engine,
                                  AUDIO_THREAD_STK, worker_prio, -2, false);
    if (engine->thread == NULL) {
        engine->thread_running = false;
        ndspSetCallback(NULL, NULL);
        ndspChnReset(AUDIO_CHANNEL);
        for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
            linearFree(engine->pcm_bufs[i]);
            engine->pcm_bufs[i] = NULL;
        }
        ndspExit();
        engine->dsp_available = false;
        snprintf(engine->error_msg, sizeof(engine->error_msg),
                 "%s", "No se pudo crear el hilo de audio");
        return false;
    }

    engine->dsp_available = true;
    engine->initialized = true;
    return true;
}

void audio_engine_shutdown(AudioEngine* engine) {
    if (engine == NULL) {
        return;
    }

    if (engine->thread != NULL) {
        LightLock_Lock(&engine->lock);
        engine->quit = true;
        LightLock_Unlock(&engine->lock);
        engine->stream_cancel = true;
        stream_buffer_set_abort(&engine->stream_buf);
        LightEvent_Signal(&engine->event);
        threadJoin(engine->thread, UINT64_MAX);
        threadFree(engine->thread);
        engine->thread = NULL;
    }

    stop_stream_download(engine);
    stream_buffer_free(&engine->stream_buf);

    if (engine->dsp_available) {
        ndspSetCallback(NULL, NULL);
        ndspChnReset(AUDIO_CHANNEL);
        for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
            if (engine->pcm_bufs[i] != NULL) {
                linearFree(engine->pcm_bufs[i]);
                engine->pcm_bufs[i] = NULL;
            }
        }
        ndspExit();
    }

    engine->dsp_available = false;
    engine->initialized = false;
}

bool audio_engine_is_available(const AudioEngine* engine) {
    return (engine != NULL && engine->dsp_available);
}

const char* audio_engine_error(const AudioEngine* engine) {
    if (engine == NULL) {
        return "";
    }
    return engine->error_msg;
}

bool audio_engine_play_file(AudioEngine* engine, const char* path) {
    if (engine == NULL || !engine->dsp_available || path == NULL || path[0] == '\0') {
        return false;
    }
    engine->stream_cancel = true;
    stream_buffer_set_abort(&engine->stream_buf);
    LightLock_Lock(&engine->lock);
    snprintf(engine->pending_path, sizeof(engine->pending_path), "%s", path);
    engine->cmd_load = true;
    engine->cmd_load_stream = false;
    engine->cmd_stop = false;
    engine->cmd_seek = false;
    engine->req_paused = false;
    engine->pub_eof = false;
    engine->pub_buffering = false;
    LightLock_Unlock(&engine->lock);
    LightEvent_Signal(&engine->event);
    return true;
}

bool audio_engine_play_stream(AudioEngine* engine,
                              const char* url,
                              AudioFormat fmt_hint,
                              bool allow_insecure_tls,
                              float known_duration_sec) {
    if (engine == NULL || !engine->dsp_available || url == NULL || url[0] == '\0') {
        return false;
    }
    engine->stream_cancel = true;
    stream_buffer_set_abort(&engine->stream_buf);
    LightLock_Lock(&engine->lock);
    snprintf(engine->stream_url, sizeof(engine->stream_url), "%s", url);
    engine->stream_fmt_hint = fmt_hint;
    engine->stream_insecure_tls = allow_insecure_tls;
    engine->stream_known_dur = known_duration_sec;
    engine->cmd_load = false;
    engine->cmd_load_stream = true;
    engine->cmd_stop = false;
    engine->cmd_seek = false;
    engine->req_paused = false;
    engine->pub_eof = false;
    engine->pub_buffering = true;
    LightLock_Unlock(&engine->lock);
    LightEvent_Signal(&engine->event);
    return true;
}

void audio_engine_toggle_pause(AudioEngine* engine) {
    if (engine == NULL || !engine->dsp_available) {
        return;
    }
    LightLock_Lock(&engine->lock);
    engine->req_paused = !engine->req_paused;
    LightLock_Unlock(&engine->lock);
    LightEvent_Signal(&engine->event);
}

void audio_engine_set_paused(AudioEngine* engine, bool paused) {
    if (engine == NULL || !engine->dsp_available) {
        return;
    }
    LightLock_Lock(&engine->lock);
    engine->req_paused = paused;
    LightLock_Unlock(&engine->lock);
    LightEvent_Signal(&engine->event);
}

void audio_engine_stop(AudioEngine* engine) {
    if (engine == NULL || !engine->dsp_available) {
        return;
    }
    LightLock_Lock(&engine->lock);
    engine->cmd_stop = true;
    engine->cmd_load = false;
    engine->cmd_seek = false;
    engine->req_paused = false;
    engine->pub_eof = false;
    LightLock_Unlock(&engine->lock);
    LightEvent_Signal(&engine->event);
}

void audio_engine_seek_relative(AudioEngine* engine, float delta_sec) {
    if (engine == NULL || !engine->dsp_available) {
        return;
    }
    LightLock_Lock(&engine->lock);
    engine->pending_seek_delta += delta_sec;
    engine->cmd_seek = true;
    LightLock_Unlock(&engine->lock);
    LightEvent_Signal(&engine->event);
}

void audio_engine_set_mute(AudioEngine* engine, bool muted) {
    if (engine == NULL || !engine->dsp_available) {
        return;
    }
    LightLock_Lock(&engine->lock);
    engine->req_muted = muted;
    LightLock_Unlock(&engine->lock);
    LightEvent_Signal(&engine->event);
}

void audio_engine_poll_state(AudioEngine* engine, AudioPlaybackSnapshot* out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (engine == NULL || !engine->dsp_available) {
        return;
    }

    LightLock_Lock(&engine->lock);
    out->playing      = engine->pub_playing;
    out->paused       = engine->pub_paused;
    out->buffering    = engine->pub_buffering;
    out->eof_reached  = engine->pub_eof;
    out->muted        = engine->pub_muted;
    out->elapsed_sec  = engine->pub_elapsed_sec;
    out->duration_sec = engine->pub_duration_sec;
    out->sample_rate  = engine->pub_sample_rate;
    memcpy(out->eq_levels, engine->pub_eq_levels, sizeof(out->eq_levels));
    if (engine->pub_eof) {
        engine->pub_eof = false;
    }
    LightLock_Unlock(&engine->lock);
}

/* ============================================================================
 * Enrutamiento de salida de audio con tapa cerrada (cdc:CHK)
 * Registro estándar del códec (página 100, registro 69): 0x20 = parlantes.
 * ============================================================================ */

#define CDC_OUT_PAGE      100
#define CDC_OUT_REG       69
#define CDC_OUT_SPEAKERS  0x20

static bool s_cdc_normal_known = false;
static u8   s_cdc_normal = 0;

static bool cdc_open_nonblocking(void) {
    srvSetBlockingPolicy(true);
    Result res = cdcChkInit();
    srvSetBlockingPolicy(false);
    return R_SUCCEEDED(res);
}

static bool cdc_read_out_reg(u8* out_val) {
    if (!cdc_open_nonblocking()) {
        return false;
    }
    bool ok = R_SUCCEEDED(CDCCHK_ReadRegisters2(CDC_OUT_PAGE, CDC_OUT_REG, out_val, 1));
    cdcChkExit();
    return ok;
}

static void cdc_write_out_reg(u8 val) {
    if (!cdc_open_nonblocking()) {
        return;
    }
    CDCCHK_WriteRegisters2(CDC_OUT_PAGE, CDC_OUT_REG, &val, 1);
    cdcChkExit();
}

void audio_engine_remember_output_route(void) {
    u8 val = 0;
    if (cdc_read_out_reg(&val)) {
        s_cdc_normal = val;
        s_cdc_normal_known = true;
    }
}

void audio_engine_route_for_lid(bool lid_closed) {
    if (!s_cdc_normal_known) {
        return;
    }
    u8 cur = 0;
    if (!cdc_read_out_reg(&cur)) {
        return;
    }
    bool headphones = false;
    DSP_GetHeadphoneStatus(&headphones);

    if (lid_closed && !headphones) {
        if (cur != CDC_OUT_SPEAKERS) {
            cdc_write_out_reg(CDC_OUT_SPEAKERS);
        }
    } else if (cur == CDC_OUT_SPEAKERS && s_cdc_normal != CDC_OUT_SPEAKERS) {
        cdc_write_out_reg(s_cdc_normal);
    }
}

void audio_engine_restore_output_route(void) {
    if (!s_cdc_normal_known || s_cdc_normal == CDC_OUT_SPEAKERS) {
        return;
    }
    u8 cur = 0;
    if (cdc_read_out_reg(&cur) && cur == CDC_OUT_SPEAKERS) {
        cdc_write_out_reg(s_cdc_normal);
    }
}
