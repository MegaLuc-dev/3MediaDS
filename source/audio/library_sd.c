#include "library_sd.h"

#include <citro2d.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "dr_wav.h"

static bool str_ends_with_ci(const char* str, const char* suffix) {
    size_t slen = strlen(str);
    size_t xlen = strlen(suffix);
    if (slen < xlen) {
        return false;
    }
    const char* p = str + (slen - xlen);
    for (size_t i = 0; i < xlen; i++) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)suffix[i])) {
            return false;
        }
    }
    return true;
}

static bool str_starts_with_ci(const char* str, size_t str_len, const char* prefix) {
    size_t plen = strlen(prefix);
    if (str_len < plen) {
        return false;
    }
    for (size_t i = 0; i < plen; i++) {
        if (tolower((unsigned char)str[i]) != tolower((unsigned char)prefix[i])) {
            return false;
        }
    }
    return true;
}

static void copy_str_clean(char* dst, size_t dst_size, const char* src, size_t src_len) {
    if (dst_size == 0) {
        return;
    }
    while (src_len > 0 && ((unsigned char)src[src_len - 1] <= ' ')) {
        src_len--;
    }
    size_t start = 0;
    while (start < src_len && ((unsigned char)src[start] <= ' ')) {
        start++;
    }
    size_t n = src_len - start;
    if (n >= dst_size) {
        n = dst_size - 1;
        while (n > 0 && ((unsigned char)src[start + n] & 0xC0u) == 0x80u) {
            n--;
        }
    }
    memcpy(dst, src + start, n);
    dst[n] = '\0';
}

static u32 read_be24(const u8* p) {
    return ((u32)p[0] << 16) | ((u32)p[1] << 8) | (u32)p[2];
}

static u32 read_be32(const u8* p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

static u32 read_le32(const u8* p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u64 read_le64(const u8* p) {
    return (u64)read_le32(p) | ((u64)read_le32(p + 4) << 32);
}

static u32 read_syncsafe(const u8* p) {
    return ((u32)(p[0] & 0x7Fu) << 21) |
           ((u32)(p[1] & 0x7Fu) << 14) |
           ((u32)(p[2] & 0x7Fu) << 7) |
           (u32)(p[3] & 0x7Fu);
}

static u32 hash_text(const char* a, const char* b) {
    u32 h = 2166136261u;
    if (a != NULL) {
        for (const unsigned char* p = (const unsigned char*)a; *p; p++) {
            h ^= *p;
            h *= 16777619u;
        }
    }
    if (b != NULL) {
        for (const unsigned char* p = (const unsigned char*)b; *p; p++) {
            h ^= *p;
            h *= 16777619u;
        }
    }
    return h;
}

static void assign_cover_palette(TrackInfo* t) {
    static const u8 pal[8][9] = {
        {0x0F, 0x3D, 0x7A, 0x0A, 0x16, 0x33, 0x3B, 0xD1, 0xFF},
        {0x0C, 0x5B, 0x6B, 0x0A, 0x22, 0x2E, 0x45, 0xF0, 0xC8},
        {0x3D, 0x1E, 0x6D, 0x16, 0x0C, 0x2B, 0xB8, 0x6E, 0xFF},
        {0x35, 0x42, 0x54, 0x13, 0x18, 0x22, 0x9C, 0xD1, 0xFF},
        {0x7A, 0x36, 0x18, 0x2B, 0x12, 0x0A, 0xFF, 0xA8, 0x45},
        {0x12, 0x5A, 0x40, 0x09, 0x24, 0x1B, 0x52, 0xF2, 0xA8},
        {0x6E, 0x1E, 0x3D, 0x29, 0x0B, 0x17, 0xFF, 0x70, 0x9E},
        {0x1D, 0x2E, 0x5C, 0x0A, 0x10, 0x24, 0x70, 0xA5, 0xFF}
    };
    u32 idx = hash_text(t->artist, t->album) % 8u;
    const u8* c = pal[idx];
    t->cover_color_a = C2D_Color32(c[0], c[1], c[2], 0xFF);
    t->cover_color_b = C2D_Color32(c[3], c[4], c[5], 0xFF);
    t->cover_accent  = C2D_Color32(c[6], c[7], c[8], 0xFF);
}

static void extract_filename_fallbacks(TrackInfo* t) {
    const char* slash = strrchr(t->path, '/');
    const char* base = (slash != NULL) ? (slash + 1) : t->path;
    const char* dot = strrchr(base, '.');
    size_t name_len = (dot != NULL && dot > base) ? (size_t)(dot - base) : strlen(base);

    if (t->title[0] == '\0') {
        copy_str_clean(t->title, sizeof(t->title), base, name_len);
        for (size_t i = 0; t->title[i] != '\0'; i++) {
            if (t->title[i] == '_') {
                t->title[i] = ' ';
            }
        }
    }
    if (t->artist[0] == '\0') {
        snprintf(t->artist, sizeof(t->artist), "%s", "Artista desconocido");
    }
    if (t->album[0] == '\0') {
        if (slash != NULL && slash > t->path) {
            const char* p = slash - 1;
            while (p > t->path && *p != '/') {
                p--;
            }
            const char* dir = (*p == '/') ? (p + 1) : p;
            size_t dlen = (size_t)(slash - dir);
            if (dlen > 0) {
                copy_str_clean(t->album, sizeof(t->album), dir, dlen);
            }
        }
        if (t->album[0] == '\0') {
            snprintf(t->album, sizeof(t->album), "%s", "Tarjeta SD");
        }
    }
}

static void build_quality_badge(TrackInfo* t) {
    const char* fmt = audio_format_name(t->format);
    float khz = (t->sample_rate > 0) ? ((float)t->sample_rate / 1000.0f) : 0.0f;

    if ((t->format == AUDIO_FMT_FLAC || t->format == AUDIO_FMT_WAV) &&
        t->bits_per_sample > 0 && khz > 0.0f) {
        snprintf(t->quality_badge, sizeof(t->quality_badge),
                 "%s · %u-bit / %.1f kHz", fmt, (unsigned)t->bits_per_sample, (double)khz);
    } else if (t->bitrate_kbps > 0 && khz > 0.0f) {
        snprintf(t->quality_badge, sizeof(t->quality_badge),
                 "%s · %u kbps / %.1f kHz", fmt, (unsigned)t->bitrate_kbps, (double)khz);
    } else if (khz > 0.0f) {
        snprintf(t->quality_badge, sizeof(t->quality_badge),
                 "%s · %.1f kHz", fmt, (double)khz);
    } else {
        snprintf(t->quality_badge, sizeof(t->quality_badge), "%s · SD", fmt);
    }
}

static void parse_vorbis_comment_block(const u8* data, size_t size, TrackInfo* t) {
    if (size < 8) {
        return;
    }
    size_t pos = 0;
    u32 vendor_len = read_le32(data + pos);
    pos += 4;
    if (vendor_len > size - pos) {
        return;
    }
    pos += vendor_len;
    if (size - pos < 4) {
        return;
    }
    u32 count = read_le32(data + pos);
    pos += 4;
    if (count > 256) {
        count = 256;
    }

    for (u32 i = 0; i < count; i++) {
        if (size - pos < 4) {
            break;
        }
        u32 clen = read_le32(data + pos);
        pos += 4;
        if (clen > size - pos) {
            break;
        }
        const char* kv = (const char*)(data + pos);
        if (str_starts_with_ci(kv, clen, "TITLE=")) {
            copy_str_clean(t->title, sizeof(t->title), kv + 6, clen - 6);
        } else if (str_starts_with_ci(kv, clen, "ARTIST=")) {
            copy_str_clean(t->artist, sizeof(t->artist), kv + 7, clen - 7);
        } else if (str_starts_with_ci(kv, clen, "ALBUM=")) {
            copy_str_clean(t->album, sizeof(t->album), kv + 6, clen - 6);
        }
        pos += clen;
    }
}

static void scan_flac_metadata(const char* path, TrackInfo* t) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }

    u8 magic[4];
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "fLaC", 4) != 0) {
        fclose(f);
        return;
    }

    bool is_last = false;
    int blocks = 0;
    while (!is_last && blocks < 32) {
        u8 hdr[4];
        if (fread(hdr, 1, 4, f) != 4) {
            break;
        }
        is_last = (hdr[0] & 0x80u) != 0;
        u8 type = hdr[0] & 0x7Fu;
        u32 len = read_be24(hdr + 1);
        blocks++;

        if (type == 0 && len >= 34) {
            u8 si[34];
            if (fread(si, 1, 34, f) != 34) {
                break;
            }
            u32 sr = ((u32)si[10] << 12) | ((u32)si[11] << 4) | ((u32)si[12] >> 4);
            u16 bps = (u16)((((u32)(si[12] & 0x01u) << 4) | ((u32)si[13] >> 4)) + 1u);
            u64 total_samples = ((u64)(si[13] & 0x0Fu) << 32) | (u64)read_be32(si + 14);
            t->sample_rate = sr;
            t->bits_per_sample = bps;
            if (sr > 0 && total_samples > 0) {
                t->duration_sec = (float)total_samples / (float)sr;
            }
            if (len > 34 && fseek(f, (long)(len - 34), SEEK_CUR) != 0) {
                break;
            }
        } else if (type == 4 && len > 0 && len <= 65536) {
            u8* buf = (u8*)malloc(len);
            if (buf == NULL) {
                break;
            }
            if (fread(buf, 1, len, f) == len) {
                parse_vorbis_comment_block(buf, len, t);
            }
            free(buf);
        } else {
            if (fseek(f, (long)len, SEEK_CUR) != 0) {
                break;
            }
        }
    }

    fclose(f);
}

static size_t read_ogg_packet(FILE* f, u8* out, size_t max_out, u64* last_granule) {
    size_t written = 0;
    for (int pages = 0; pages < 16; pages++) {
        u8 hdr[27];
        if (fread(hdr, 1, 27, f) != 27 || memcmp(hdr, "OggS", 4) != 0) {
            break;
        }
        if (last_granule != NULL) {
            *last_granule = read_le64(hdr + 6);
        }
        u8 segs = hdr[26];
        u8 laces[255];
        if (fread(laces, 1, segs, f) != segs) {
            break;
        }
        size_t page_len = 0;
        bool packet_done = false;
        for (int i = 0; i < segs; i++) {
            page_len += laces[i];
            if (laces[i] < 255) {
                packet_done = true;
            }
        }
        size_t to_read = page_len;
        if (written + to_read > max_out) {
            size_t fit = (max_out > written) ? (max_out - written) : 0;
            if (fit > 0 && fread(out + written, 1, fit, f) != fit) {
                break;
            }
            written += fit;
            if (page_len > fit) {
                fseek(f, (long)(page_len - fit), SEEK_CUR);
            }
        } else {
            if (to_read > 0 && fread(out + written, 1, to_read, f) != to_read) {
                break;
            }
            written += to_read;
        }
        if (packet_done) {
            break;
        }
    }
    return written;
}

static void scan_ogg_metadata(const char* path, TrackInfo* t) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }

    u8 pkt[16384];
    size_t id_len = read_ogg_packet(f, pkt, sizeof(pkt), NULL);
    if (id_len >= 28 && pkt[0] == 0x01 && memcmp(pkt + 1, "vorbis", 6) == 0) {
        t->sample_rate = read_le32(pkt + 12);
        s32 nom_br = (s32)read_le32(pkt + 20);
        if (nom_br > 0) {
            t->bitrate_kbps = (u16)(nom_br / 1000);
        }
    }

    size_t cm_len = read_ogg_packet(f, pkt, sizeof(pkt), NULL);
    if (cm_len >= 15 && pkt[0] == 0x03 && memcmp(pkt + 1, "vorbis", 6) == 0) {
        parse_vorbis_comment_block(pkt + 7, cm_len - 7, t);
    }

    /* Sondeo rápido de los últimos 8 KB para estimar duración desde granule_pos */
    if (t->sample_rate > 0 && fseek(f, 0, SEEK_END) == 0) {
        long fsize = ftell(f);
        long tail = (fsize > 8192) ? 8192 : fsize;
        if (tail > 16 && fseek(f, fsize - tail, SEEK_SET) == 0) {
            u8 buf[8192];
            size_t got = fread(buf, 1, (size_t)tail, f);
            u64 best_granule = 0;
            for (size_t i = 0; i + 14 <= got; i++) {
                if (memcmp(buf + i, "OggS", 4) == 0 && buf[i + 4] == 0) {
                    u64 g = read_le64(buf + i + 6);
                    if (g != 0xFFFFFFFFFFFFFFFFULL && g > best_granule) {
                        best_granule = g;
                    }
                }
            }
            if (best_granule > 0) {
                t->duration_sec = (float)best_granule / (float)t->sample_rate;
            }
        }
    }

    fclose(f);
}

static void decode_id3_text(const u8* payload, size_t size, char* out, size_t out_size) {
    if (size < 2 || out_size == 0) {
        return;
    }
    u8 enc = payload[0];
    const u8* txt = payload + 1;
    size_t tlen = size - 1;

    if (enc == 0 || enc == 3) {
        /* ISO-8859-1 / UTF-8 */
        copy_str_clean(out, out_size, (const char*)txt, tlen);
    } else if (enc == 1 || enc == 2) {
        /* UTF-16 básico -> UTF-8 ASCII/Latin-1 */
        bool le = (enc == 1);
        size_t pos = 0;
        if (enc == 1 && tlen >= 2) {
            if (txt[0] == 0xFE && txt[1] == 0xFF) {
                le = false;
                pos = 2;
            } else if (txt[0] == 0xFF && txt[1] == 0xFE) {
                le = true;
                pos = 2;
            }
        }
        size_t w = 0;
        while (pos + 1 < tlen && w + 2 < out_size) {
            u16 ch = le ? (u16)(txt[pos] | ((u16)txt[pos + 1] << 8))
                        : (u16)(((u16)txt[pos] << 8) | txt[pos + 1]);
            pos += 2;
            if (ch == 0) {
                break;
            }
            if (ch < 0x80) {
                out[w++] = (char)ch;
            } else if (ch < 0x800 && w + 3 < out_size) {
                out[w++] = (char)(0xC0u | (ch >> 6));
                out[w++] = (char)(0x80u | (ch & 0x3Fu));
            }
        }
        out[w] = '\0';
        size_t final_len = strlen(out);
        copy_str_clean(out, out_size, out, final_len);
    }
}

static bool parse_mp3_frame_header(const u8* h, u32* out_sr, u16* out_br) {
    if (h[0] != 0xFF || (h[1] & 0xE0u) != 0xE0u) {
        return false;
    }
    u8 ver = (h[1] >> 3) & 0x03u;
    u8 layer = (h[1] >> 1) & 0x03u;
    u8 br_idx = (h[2] >> 4) & 0x0Fu;
    u8 sr_idx = (h[2] >> 2) & 0x03u;

    if (ver == 1 || layer == 0 || br_idx == 0 || br_idx == 15 || sr_idx == 3) {
        return false;
    }

    static const u32 sr_v1[3]   = {44100, 48000, 32000};
    static const u32 sr_v2[3]   = {22050, 24000, 16000};
    static const u32 sr_v25[3]  = {11025, 12000, 8000};
    static const u16 br_v1l3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static const u16 br_v2l3[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};

    u32 sr = 0;
    u16 br = 0;
    if (ver == 3) {
        sr = sr_v1[sr_idx];
        br = br_v1l3[br_idx];
    } else if (ver == 2) {
        sr = sr_v2[sr_idx];
        br = br_v2l3[br_idx];
    } else {
        sr = sr_v25[sr_idx];
        br = br_v2l3[br_idx];
    }

    if (sr == 0 || br == 0) {
        return false;
    }
    *out_sr = sr;
    *out_br = br;
    return true;
}

static void scan_mp3_metadata(const char* path, TrackInfo* t) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }

    long fsize = 0;
    if (fseek(f, 0, SEEK_END) == 0) {
        fsize = ftell(f);
        rewind(f);
    }

    long audio_start = 0;
    u8 id3_hdr[10];
    if (fread(id3_hdr, 1, 10, f) == 10 && memcmp(id3_hdr, "ID3", 3) == 0) {
        u8 major = id3_hdr[3];
        u32 tag_size = read_syncsafe(id3_hdr + 6);
        audio_start = 10L + (long)tag_size;

        u32 read_limit = (tag_size > 65536u) ? 65536u : tag_size;
        u8* tag_buf = (u8*)malloc(read_limit);
        if (tag_buf != NULL) {
            size_t got = fread(tag_buf, 1, read_limit, f);
            size_t pos = 0;
            while (pos + 10 <= got) {
                const char* fid = (const char*)(tag_buf + pos);
                if (fid[0] == 0) {
                    break;
                }
                u32 frame_size = (major == 4) ? read_syncsafe(tag_buf + pos + 4)
                                              : read_be32(tag_buf + pos + 4);
                pos += 10;
                if (frame_size == 0 || frame_size > got - pos) {
                    break;
                }
                if (memcmp(fid, "TIT2", 4) == 0) {
                    decode_id3_text(tag_buf + pos, frame_size, t->title, sizeof(t->title));
                } else if (memcmp(fid, "TPE1", 4) == 0) {
                    decode_id3_text(tag_buf + pos, frame_size, t->artist, sizeof(t->artist));
                } else if (memcmp(fid, "TALB", 4) == 0) {
                    decode_id3_text(tag_buf + pos, frame_size, t->album, sizeof(t->album));
                }
                pos += frame_size;
            }
            free(tag_buf);
        }
    }

    /* Buscar primer frame MPEG para obtener frecuencia y bitrate */
    if (audio_start < fsize && fseek(f, audio_start, SEEK_SET) == 0) {
        u8 probe[4096];
        size_t got = fread(probe, 1, sizeof(probe), f);
        for (size_t i = 0; i + 4 <= got; i++) {
            u32 sr = 0;
            u16 br = 0;
            if (parse_mp3_frame_header(probe + i, &sr, &br)) {
                t->sample_rate = sr;
                t->bitrate_kbps = br;
                if (fsize > audio_start) {
                    long audio_bytes = fsize - audio_start;
                    t->duration_sec = (float)(audio_bytes * 8.0) / (float)(br * 1000.0);
                }
                break;
            }
        }
    }

    /* Respaldo ID3v1 si faltan etiquetas */
    if ((t->title[0] == '\0' || t->artist[0] == '\0' || t->album[0] == '\0') &&
        fsize >= 128 && fseek(f, fsize - 128, SEEK_SET) == 0) {
        u8 v1[128];
        if (fread(v1, 1, 128, f) == 128 && memcmp(v1, "TAG", 3) == 0) {
            if (t->title[0] == '\0') {
                copy_str_clean(t->title, sizeof(t->title), (const char*)(v1 + 3), 30);
            }
            if (t->artist[0] == '\0') {
                copy_str_clean(t->artist, sizeof(t->artist), (const char*)(v1 + 33), 30);
            }
            if (t->album[0] == '\0') {
                copy_str_clean(t->album, sizeof(t->album), (const char*)(v1 + 63), 30);
            }
        }
    }

    fclose(f);
}

static void scan_wav_metadata(const char* path, TrackInfo* t) {
    drwav wav;
    if (!drwav_init_file(&wav, path, NULL)) {
        return;
    }
    t->sample_rate = wav.sampleRate;
    t->bits_per_sample = wav.bitsPerSample;
    if (wav.sampleRate > 0 && wav.totalPCMFrameCount > 0) {
        t->duration_sec = (float)wav.totalPCMFrameCount / (float)wav.sampleRate;
    }
    drwav_uninit(&wav);
}

AudioFormat library_detect_format(const char* path) {
    if (path == NULL) {
        return AUDIO_FMT_UNKNOWN;
    }
    if (str_ends_with_ci(path, ".flac")) return AUDIO_FMT_FLAC;
    if (str_ends_with_ci(path, ".mp3"))  return AUDIO_FMT_MP3;
    if (str_ends_with_ci(path, ".wav"))  return AUDIO_FMT_WAV;
    if (str_ends_with_ci(path, ".ogg"))  return AUDIO_FMT_OGG;
    return AUDIO_FMT_UNKNOWN;
}

const char* audio_format_name(AudioFormat fmt) {
    switch (fmt) {
        case AUDIO_FMT_FLAC: return "FLAC";
        case AUDIO_FMT_MP3:  return "MP3";
        case AUDIO_FMT_WAV:  return "WAV";
        case AUDIO_FMT_OGG:  return "OGG";
        default:             return "AUDIO";
    }
}

static int compare_tracks_by_title(const void* a, const void* b) {
    const TrackInfo* ta = (const TrackInfo*)a;
    const TrackInfo* tb = (const TrackInfo*)b;
    const char* sa = ta->title;
    const char* sb = tb->title;
    while (*sa && *sb) {
        int ca = tolower((unsigned char)*sa);
        int cb = tolower((unsigned char)*sb);
        if (ca != cb) {
            return ca - cb;
        }
        sa++;
        sb++;
    }
    return tolower((unsigned char)*sa) - tolower((unsigned char)*sb);
}

static void scan_dir_recursive(const char* dir_path, int depth,
                               TrackInfo* out_tracks, int max_tracks, int* count) {
    if (depth > 2 || *count >= max_tracks) {
        return;
    }

    DIR* dir = opendir(dir_path);
    if (dir == NULL) {
        return;
    }

    struct dirent* ent;
    while ((ent = readdir(dir)) != NULL && *count < max_tracks) {
        if (ent->d_name[0] == '.') {
            continue;
        }

        char full_path[320];
        size_t dlen = strlen(dir_path);
        const char* sep = (dlen > 0 && dir_path[dlen - 1] == '/') ? "" : "/";
        int n = snprintf(full_path, sizeof(full_path), "%s%s%s", dir_path, sep, ent->d_name);
        if (n < 0 || (size_t)n >= sizeof(full_path)) {
            continue;
        }

        struct stat st;
        if (stat(full_path, &st) != 0) {
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            scan_dir_recursive(full_path, depth + 1, out_tracks, max_tracks, count);
            continue;
        }

        AudioFormat fmt = library_detect_format(full_path);
        if (fmt == AUDIO_FMT_UNKNOWN) {
            continue;
        }

        TrackInfo* t = &out_tracks[*count];
        memset(t, 0, sizeof(*t));
        snprintf(t->path, sizeof(t->path), "%s", full_path);
        t->format = fmt;
        t->source = SRC_SD;

        switch (fmt) {
            case AUDIO_FMT_FLAC: scan_flac_metadata(full_path, t); break;
            case AUDIO_FMT_OGG:  scan_ogg_metadata(full_path, t);  break;
            case AUDIO_FMT_MP3:  scan_mp3_metadata(full_path, t);  break;
            case AUDIO_FMT_WAV:  scan_wav_metadata(full_path, t);  break;
            default:             break;
        }

        extract_filename_fallbacks(t);
        build_quality_badge(t);
        assign_cover_palette(t);
        (*count)++;
    }

    closedir(dir);
}

int library_sd_scan(const char* music_dir, TrackInfo* out_tracks, int max_tracks) {
    if (out_tracks == NULL || max_tracks <= 0) {
        return 0;
    }

    int count = 0;
    const char* primary = (music_dir != NULL && music_dir[0] != '\0')
                              ? music_dir
                              : DEFAULT_MUSIC_DIR;

    scan_dir_recursive(primary, 0, out_tracks, max_tracks, &count);

    if (strcmp(primary, ALT_MUSIC_DIR) != 0 && count < max_tracks) {
        scan_dir_recursive(ALT_MUSIC_DIR, 0, out_tracks, max_tracks, &count);
    }

    if (count > 1) {
        qsort(out_tracks, (size_t)count, sizeof(TrackInfo), compare_tracks_by_title);
    }

    return count;
}
