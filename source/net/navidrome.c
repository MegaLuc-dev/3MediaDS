#include "navidrome.h"
#include "app_state.h"
#include "net_client.h"

#include "cJSON.h"
#include "mbedtls/md5.h"
#include "stb_image.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SUBSONIC_API_VERSION "1.16.1"
#define SUBSONIC_CLIENT_NAME "3MediaDS"
#define NAVI_THREAD_STK      (64 * 1024)
#define NAVI_JSON_MAX        (1024 * 1024)
#define NAVI_COVER_MAX       (512 * 1024)
#define COVER_TEX_SIZE       128

typedef struct {
    LightLock   lock;
    LightEvent  event;
    Thread      thread;
    bool        initialized;
    bool        quit;
    volatile bool cancel;

    /* Peticiones pendientes */
    bool        req_albums;
    bool        req_songs;
    bool        req_star;
    bool        req_cover;
    AppConfig   req_cfg;
    char        req_album_id[64];
    char        req_album_name[96];
    char        req_star_id[64];
    bool        req_star_val;
    char        req_cover_id[64];

    /* Resultados listos para el hilo principal */
    bool           has_albums;
    NavidromeAlbum albums[MAX_NAVI_ALBUMS];
    int            album_count;

    bool           has_songs;
    TrackInfo*     songs;
    int            song_count;
    char           songs_album_name[96];

    bool           has_error;
    char           error_msg[96];

    bool           has_star_result;
    bool           star_result_ok;
    bool           star_result_val;

    bool           has_cover;
    u8*            cover_rgba;
    int            cover_w;
    int            cover_h;
    char           cover_id[64];
} NaviWorker;

static NaviWorker s_navi;

static void ensure_cover_cache_dirs(void) {
    if (mkdir(CONFIG_DIR_ROOT, 0777) != 0 && errno != EEXIST) {
        /* Continuar si la SD no permite crear el directorio */
    }
    if (mkdir(CONFIG_DIR_APP, 0777) != 0 && errno != EEXIST) {
        /* Continuar */
    }
    if (mkdir(CONFIG_DIR_CACHE, 0777) != 0 && errno != EEXIST) {
        /* Continuar */
    }
    if (mkdir(CONFIG_DIR_COVERS, 0777) != 0 && errno != EEXIST) {
        /* Continuar */
    }
}

static void make_salt(char out[17]) {
    static const char hex[] = "0123456789abcdef";
    u64 tick = osGetTime() ^ (u64)svcGetSystemTick();
    for (int i = 0; i < 16; i++) {
        tick ^= tick << 13;
        tick ^= tick >> 7;
        tick ^= tick << 17;
        out[i] = hex[tick & 0xFu];
    }
    out[16] = '\0';
}

static void build_md5_token(const char* password, const char* salt, char out_hex[33]) {
    char combined[256];
    snprintf(combined, sizeof(combined), "%s%s",
             password != NULL ? password : "",
             salt != NULL ? salt : "");
    unsigned char digest[16];
    mbedtls_md5_ret((const unsigned char*)combined, strlen(combined), digest);

    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out_hex[i * 2]     = hex[(digest[i] >> 4) & 0xFu];
        out_hex[i * 2 + 1] = hex[digest[i] & 0xFu];
    }
    out_hex[32] = '\0';
}

static bool build_subsonic_url(const NavidromeConfig* cfg, const char* endpoint,
                               const char* extra_query, char* out, size_t out_size) {
    if (cfg == NULL || endpoint == NULL || out == NULL || out_size == 0) {
        return false;
    }
    if (cfg->server_url[0] == '\0' || cfg->username[0] == '\0') {
        return false;
    }

    char salt[17];
    char token[33];
    make_salt(salt);
    build_md5_token(cfg->password_or_token, salt, token);

    char* user_esc = net_client_url_escape(cfg->username);
    if (user_esc == NULL) {
        return false;
    }

    int n = snprintf(out, out_size,
                     "%s/rest/%s?u=%s&t=%s&s=%s&v=%s&c=%s&f=json%s%s",
                     cfg->server_url, endpoint, user_esc, token, salt,
                     SUBSONIC_API_VERSION, SUBSONIC_CLIENT_NAME,
                     (extra_query != NULL && extra_query[0] != '\0') ? "&" : "",
                     (extra_query != NULL) ? extra_query : "");
    free(user_esc);
    return (n > 0 && (size_t)n < out_size);
}

static void assign_navi_cover_palette(TrackInfo* t) {
    t->cover_color_a = C2D_Color32(0x0E, 0x3D, 0x6E, 0xFF);
    t->cover_color_b = C2D_Color32(0x08, 0x18, 0x2F, 0xFF);
    t->cover_accent  = C2D_Color32(0x38, 0xCE, 0xFF, 0xFF);
}

static void sanitize_cache_key(const char* src, char* dst, size_t dst_size) {
    size_t w = 0;
    for (size_t i = 0; src[i] != '\0' && w + 1 < dst_size; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_') {
            dst[w++] = (char)c;
        } else {
            dst[w++] = '_';
        }
    }
    dst[w] = '\0';
}

static bool load_cover_from_cache(const char* cover_id, u8** out_rgba, int* out_w, int* out_h) {
    char safe[64];
    sanitize_cache_key(cover_id, safe, sizeof(safe));
    if (safe[0] == '\0') {
        return false;
    }

    char path[192];
    snprintf(path, sizeof(path), "%s/%s.img", CONFIG_DIR_COVERS, safe);
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    long sz = ftell(f);
    if (sz <= 0 || (size_t)sz > NAVI_COVER_MAX) {
        fclose(f);
        return false;
    }
    rewind(f);

    u8* raw = (u8*)malloc((size_t)sz);
    if (raw == NULL) {
        fclose(f);
        return false;
    }
    size_t got = fread(raw, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) {
        free(raw);
        return false;
    }

    int w = 0, h = 0, comp = 0;
    u8* rgba = stbi_load_from_memory(raw, (int)got, &w, &h, &comp, 4);
    free(raw);
    if (rgba == NULL || w <= 0 || h <= 0) {
        if (rgba != NULL) {
            stbi_image_free(rgba);
        }
        return false;
    }

    *out_rgba = rgba;
    *out_w = w;
    *out_h = h;
    return true;
}

static void save_cover_to_cache(const char* cover_id, const u8* raw, size_t size) {
    if (raw == NULL || size == 0 || size > NAVI_COVER_MAX) {
        return;
    }
    ensure_cover_cache_dirs();
    char safe[64];
    sanitize_cache_key(cover_id, safe, sizeof(safe));
    if (safe[0] == '\0') {
        return;
    }

    char path[192];
    snprintf(path, sizeof(path), "%s/%s.img", CONFIG_DIR_COVERS, safe);
    FILE* f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(raw, 1, size, f);
        fclose(f);
    }
}

static void set_worker_error(const char* msg) {
    LightLock_Lock(&s_navi.lock);
    snprintf(s_navi.error_msg, sizeof(s_navi.error_msg), "%s", msg);
    s_navi.has_error = true;
    LightLock_Unlock(&s_navi.lock);
}

static bool check_subsonic_ok(const cJSON* root, const cJSON** out_body, char* err, size_t err_sz) {
    const cJSON* resp = cJSON_GetObjectItemCaseSensitive(root, "subsonic-response");
    if (!cJSON_IsObject(resp)) {
        snprintf(err, err_sz, "%s", "Respuesta Subsonic inválida");
        return false;
    }
    const cJSON* status = cJSON_GetObjectItemCaseSensitive(resp, "status");
    if (!cJSON_IsString(status) || strcmp(status->valuestring, "ok") != 0) {
        const cJSON* eobj = cJSON_GetObjectItemCaseSensitive(resp, "error");
        const cJSON* emsg = cJSON_IsObject(eobj)
                                ? cJSON_GetObjectItemCaseSensitive(eobj, "message")
                                : NULL;
        snprintf(err, err_sz, "%s",
                 (cJSON_IsString(emsg) && emsg->valuestring != NULL)
                     ? emsg->valuestring
                     : "Error del servidor Navidrome");
        return false;
    }
    if (out_body != NULL) {
        *out_body = resp;
    }
    return true;
}

static void fetch_albums(const AppConfig* cfg) {
    char url[640];
    if (!build_subsonic_url(&cfg->navidrome, "getAlbumList2",
                            "type=alphabeticalByName&size=50",
                            url, sizeof(url))) {
        set_worker_error("Configura navidrome en config.json");
        return;
    }

    NetResponse resp;
    if (!net_client_http_get_buffer(url, cfg->navidrome.allow_insecure_tls,
                                    NAVI_JSON_MAX, &s_navi.cancel, &resp)) {
        if (!s_navi.cancel) {
            set_worker_error("No se pudo conectar a Navidrome");
        }
        return;
    }

    cJSON* root = cJSON_Parse((const char*)resp.data);
    net_response_free(&resp);
    if (root == NULL) {
        set_worker_error("JSON inválido desde Navidrome");
        return;
    }

    const cJSON* body = NULL;
    char err[96];
    if (!check_subsonic_ok(root, &body, err, sizeof(err))) {
        cJSON_Delete(root);
        set_worker_error(err);
        return;
    }

    const cJSON* list_obj = cJSON_GetObjectItemCaseSensitive(body, "albumList2");
    const cJSON* arr = cJSON_IsObject(list_obj)
                           ? cJSON_GetObjectItemCaseSensitive(list_obj, "album")
                           : NULL;

    NavidromeAlbum parsed[MAX_NAVI_ALBUMS];
    int count = 0;

    if (cJSON_IsArray(arr)) {
        const cJSON* item = NULL;
        cJSON_ArrayForEach(item, arr) {
            if (count >= MAX_NAVI_ALBUMS) {
                break;
            }
            const cJSON* id = cJSON_GetObjectItemCaseSensitive(item, "id");
            const cJSON* name = cJSON_GetObjectItemCaseSensitive(item, "name");
            const cJSON* artist = cJSON_GetObjectItemCaseSensitive(item, "artist");
            const cJSON* cover = cJSON_GetObjectItemCaseSensitive(item, "coverArt");
            const cJSON* sc = cJSON_GetObjectItemCaseSensitive(item, "songCount");
            const cJSON* yr = cJSON_GetObjectItemCaseSensitive(item, "year");

            NavidromeAlbum* a = &parsed[count];
            memset(a, 0, sizeof(*a));
            if (cJSON_IsString(id) && id->valuestring != NULL) {
                snprintf(a->id, sizeof(a->id), "%s", id->valuestring);
            }
            snprintf(a->title, sizeof(a->title), "%s",
                     (cJSON_IsString(name) && name->valuestring != NULL)
                         ? name->valuestring : "Sin título");
            snprintf(a->artist, sizeof(a->artist), "%s",
                     (cJSON_IsString(artist) && artist->valuestring != NULL)
                         ? artist->valuestring : "Artista desconocido");
            if (cJSON_IsString(cover) && cover->valuestring != NULL) {
                snprintf(a->cover_art_id, sizeof(a->cover_art_id), "%s", cover->valuestring);
            }
            a->song_count = cJSON_IsNumber(sc) ? (int)sc->valuedouble : 0;
            a->year = cJSON_IsNumber(yr) ? (int)yr->valuedouble : 0;
            count++;
        }
    }

    cJSON_Delete(root);

    LightLock_Lock(&s_navi.lock);
    memcpy(s_navi.albums, parsed, sizeof(NavidromeAlbum) * (size_t)count);
    s_navi.album_count = count;
    s_navi.has_albums = true;
    LightLock_Unlock(&s_navi.lock);
}

static void fetch_album_songs(const AppConfig* cfg, const char* album_id, const char* album_name) {
    char* id_esc = net_client_url_escape(album_id);
    if (id_esc == NULL) {
        set_worker_error("Error codificando ID de álbum");
        return;
    }

    char extra[128];
    snprintf(extra, sizeof(extra), "id=%s", id_esc);
    free(id_esc);

    char url[640];
    if (!build_subsonic_url(&cfg->navidrome, "getAlbum", extra, url, sizeof(url))) {
        set_worker_error("URL de álbum inválida");
        return;
    }

    NetResponse resp;
    if (!net_client_http_get_buffer(url, cfg->navidrome.allow_insecure_tls,
                                    NAVI_JSON_MAX, &s_navi.cancel, &resp)) {
        if (!s_navi.cancel) {
            set_worker_error("Error descargando canciones");
        }
        return;
    }

    cJSON* root = cJSON_Parse((const char*)resp.data);
    net_response_free(&resp);
    if (root == NULL) {
        set_worker_error("JSON inválido en álbum");
        return;
    }

    const cJSON* body = NULL;
    char err[96];
    if (!check_subsonic_ok(root, &body, err, sizeof(err))) {
        cJSON_Delete(root);
        set_worker_error(err);
        return;
    }

    const cJSON* album_obj = cJSON_GetObjectItemCaseSensitive(body, "album");
    const cJSON* arr = cJSON_IsObject(album_obj)
                           ? cJSON_GetObjectItemCaseSensitive(album_obj, "song")
                           : NULL;

    int count = 0;
    if (cJSON_IsArray(arr) && s_navi.songs != NULL) {
        const cJSON* item = NULL;
        cJSON_ArrayForEach(item, arr) {
            if (count >= MAX_NAVI_SONGS) {
                break;
            }
            TrackInfo* t = &s_navi.songs[count];
            memset(t, 0, sizeof(*t));
            t->source = SRC_NAVIDROME;

            const cJSON* id = cJSON_GetObjectItemCaseSensitive(item, "id");
            const cJSON* title = cJSON_GetObjectItemCaseSensitive(item, "title");
            const cJSON* artist = cJSON_GetObjectItemCaseSensitive(item, "artist");
            const cJSON* album = cJSON_GetObjectItemCaseSensitive(item, "album");
            const cJSON* cover = cJSON_GetObjectItemCaseSensitive(item, "coverArt");
            const cJSON* dur = cJSON_GetObjectItemCaseSensitive(item, "duration");
            const cJSON* suffix = cJSON_GetObjectItemCaseSensitive(item, "suffix");
            const cJSON* br = cJSON_GetObjectItemCaseSensitive(item, "bitRate");
            const cJSON* starred = cJSON_GetObjectItemCaseSensitive(item, "starred");

            if (cJSON_IsString(id) && id->valuestring != NULL) {
                snprintf(t->navidrome_id, sizeof(t->navidrome_id), "%s", id->valuestring);
            }
            snprintf(t->title, sizeof(t->title), "%s",
                     (cJSON_IsString(title) && title->valuestring != NULL)
                         ? title->valuestring : "Sin título");
            snprintf(t->artist, sizeof(t->artist), "%s",
                     (cJSON_IsString(artist) && artist->valuestring != NULL)
                         ? artist->valuestring : "Artista desconocido");
            snprintf(t->album, sizeof(t->album), "%s",
                     (cJSON_IsString(album) && album->valuestring != NULL)
                         ? album->valuestring : (album_name != NULL ? album_name : "Navidrome"));
            if (cJSON_IsString(cover) && cover->valuestring != NULL) {
                snprintf(t->cover_art_id, sizeof(t->cover_art_id), "%s", cover->valuestring);
            }
            t->duration_sec = cJSON_IsNumber(dur) ? (float)dur->valuedouble : 0.0f;
            t->bitrate_kbps = cJSON_IsNumber(br) ? (u16)br->valuedouble : 0;
            t->starred = (starred != NULL && !cJSON_IsNull(starred));

            if (cfg->navidrome.prefer_raw_flac) {
                const char* sf = (cJSON_IsString(suffix) && suffix->valuestring != NULL)
                                     ? suffix->valuestring : "flac";
                t->format = (strcmp(sf, "mp3") == 0) ? AUDIO_FMT_MP3 : AUDIO_FMT_FLAC;
                snprintf(t->quality_badge, sizeof(t->quality_badge),
                         "%s · Stream raw", audio_format_name(t->format));
            } else {
                t->format = AUDIO_FMT_MP3;
                snprintf(t->quality_badge, sizeof(t->quality_badge),
                         "%s · %d kbps",
                         cfg->navidrome.fallback_transcode_format,
                         cfg->navidrome.max_bitrate);
            }
            assign_navi_cover_palette(t);
            count++;
        }
    }

    cJSON_Delete(root);

    LightLock_Lock(&s_navi.lock);
    s_navi.song_count = count;
    snprintf(s_navi.songs_album_name, sizeof(s_navi.songs_album_name),
             "%s", album_name != NULL ? album_name : "Álbum");
    s_navi.has_songs = true;
    LightLock_Unlock(&s_navi.lock);
}

static void fetch_star(const AppConfig* cfg, const char* track_id, bool star) {
    char* id_esc = net_client_url_escape(track_id);
    if (id_esc == NULL) {
        return;
    }

    char extra[128];
    snprintf(extra, sizeof(extra), "id=%s", id_esc);
    free(id_esc);

    char url[640];
    if (!build_subsonic_url(&cfg->navidrome, star ? "star" : "unstar",
                            extra, url, sizeof(url))) {
        return;
    }

    NetResponse resp;
    bool ok = net_client_http_get_buffer(url, cfg->navidrome.allow_insecure_tls,
                                         65536u, &s_navi.cancel, &resp);
    if (ok && resp.data != NULL) {
        cJSON* root = cJSON_Parse((const char*)resp.data);
        if (root != NULL) {
            char err[96];
            ok = check_subsonic_ok(root, NULL, err, sizeof(err));
            cJSON_Delete(root);
        }
    }
    net_response_free(&resp);

    LightLock_Lock(&s_navi.lock);
    s_navi.star_result_ok = ok;
    s_navi.star_result_val = star;
    s_navi.has_star_result = true;
    LightLock_Unlock(&s_navi.lock);
}

static void fetch_cover(const AppConfig* cfg, const char* cover_id) {
    if (cover_id == NULL || cover_id[0] == '\0') {
        return;
    }

    u8* rgba = NULL;
    int w = 0, h = 0;

    if (!load_cover_from_cache(cover_id, &rgba, &w, &h)) {
        char* id_esc = net_client_url_escape(cover_id);
        if (id_esc == NULL) {
            return;
        }
        char extra[160];
        snprintf(extra, sizeof(extra), "id=%s&size=%d", id_esc, COVER_TEX_SIZE);
        free(id_esc);

        char url[640];
        if (!build_subsonic_url(&cfg->navidrome, "getCoverArt", extra, url, sizeof(url))) {
            return;
        }

        NetResponse resp;
        if (!net_client_http_get_buffer(url, cfg->navidrome.allow_insecure_tls,
                                        NAVI_COVER_MAX, &s_navi.cancel, &resp)) {
            return;
        }

        int comp = 0;
        rgba = stbi_load_from_memory(resp.data, (int)resp.size, &w, &h, &comp, 4);
        if (rgba != NULL && w > 0 && h > 0) {
            save_cover_to_cache(cover_id, resp.data, resp.size);
        } else if (rgba != NULL) {
            stbi_image_free(rgba);
            rgba = NULL;
        }
        net_response_free(&resp);
    }

    if (rgba == NULL) {
        return;
    }

    LightLock_Lock(&s_navi.lock);
    if (s_navi.cover_rgba != NULL) {
        stbi_image_free(s_navi.cover_rgba);
    }
    s_navi.cover_rgba = rgba;
    s_navi.cover_w = w;
    s_navi.cover_h = h;
    snprintf(s_navi.cover_id, sizeof(s_navi.cover_id), "%s", cover_id);
    s_navi.has_cover = true;
    LightLock_Unlock(&s_navi.lock);
}

static void navi_thread_main(void* arg) {
    (void)arg;
    while (true) {
        bool do_quit = false;
        bool do_albums = false;
        bool do_songs = false;
        bool do_star = false;
        bool do_cover = false;
        AppConfig cfg;
        char album_id[64] = {0};
        char album_name[96] = {0};
        char star_id[64] = {0};
        bool star_val = false;
        char cover_id[64] = {0};

        LightLock_Lock(&s_navi.lock);
        do_quit = s_navi.quit;
        do_albums = s_navi.req_albums;
        do_songs = s_navi.req_songs;
        do_star = s_navi.req_star;
        do_cover = s_navi.req_cover;
        cfg = s_navi.req_cfg;
        if (do_songs) {
            snprintf(album_id, sizeof(album_id), "%s", s_navi.req_album_id);
            snprintf(album_name, sizeof(album_name), "%s", s_navi.req_album_name);
        }
        if (do_star) {
            snprintf(star_id, sizeof(star_id), "%s", s_navi.req_star_id);
            star_val = s_navi.req_star_val;
        }
        if (do_cover) {
            snprintf(cover_id, sizeof(cover_id), "%s", s_navi.req_cover_id);
        }
        s_navi.req_albums = false;
        s_navi.req_songs = false;
        s_navi.req_star = false;
        s_navi.req_cover = false;
        s_navi.cancel = false;
        LightLock_Unlock(&s_navi.lock);

        if (do_quit) {
            break;
        }

        if (do_albums) {
            fetch_albums(&cfg);
        }
        if (do_songs && !s_navi.cancel) {
            fetch_album_songs(&cfg, album_id, album_name);
        }
        if (do_star && !s_navi.cancel) {
            fetch_star(&cfg, star_id, star_val);
        }
        if (do_cover && !s_navi.cancel) {
            fetch_cover(&cfg, cover_id);
        }

        if (!do_albums && !do_songs && !do_star && !do_cover) {
            LightEvent_WaitTimeout(&s_navi.event, 50000000LL);
        }
    }
}

static bool upload_rgba_to_cover_tex(AppState* app, const u8* rgba, int w, int h, const char* id) {
    if (app == NULL || rgba == NULL || w <= 0 || h <= 0) {
        return false;
    }

    if (app->player.cover_tex_loaded) {
        C3D_TexDelete(&app->player.cover_tex);
        app->player.cover_tex_loaded = false;
        app->player.cover_tex_id[0] = '\0';
    }

    if (!C3D_TexInit(&app->player.cover_tex, COVER_TEX_SIZE, COVER_TEX_SIZE, GPU_RGBA8)) {
        return false;
    }

    u32* dst = (u32*)app->player.cover_tex.data;
    memset(dst, 0, (size_t)COVER_TEX_SIZE * COVER_TEX_SIZE * sizeof(u32));

    static const u8 morton[8][8] = {
        { 0,  1,  4,  5, 16, 17, 20, 21 },
        { 2,  3,  6,  7, 18, 19, 22, 23 },
        { 8,  9, 12, 13, 24, 25, 28, 29 },
        {10, 11, 14, 15, 26, 27, 30, 31 },
        {32, 33, 36, 37, 48, 49, 52, 53 },
        {34, 35, 38, 39, 50, 51, 54, 55 },
        {40, 41, 44, 45, 56, 57, 60, 61 },
        {42, 43, 46, 47, 58, 59, 62, 63 }
    };

    const int tiles_x = COVER_TEX_SIZE / 8;
    const u32* src32 = (const u32*)rgba;

    for (int y = 0; y < COVER_TEX_SIZE; y++) {
        int sy = (y * h) / COVER_TEX_SIZE;
        for (int x = 0; x < COVER_TEX_SIZE; x++) {
            int sx = (x * w) / COVER_TEX_SIZE;
            int idx = ((y / 8) * tiles_x + (x / 8)) * 64 + morton[y % 8][x % 8];
            u32 col = src32[sy * w + sx];
            /* GPU_RGBA8 espera R en el byte alto: 0xRRGGBBAA */
            dst[idx] = ((col & 0xFFu) << 24) |
                       (((col >> 8) & 0xFFu) << 16) |
                       (((col >> 16) & 0xFFu) << 8) |
                       (col >> 24);
        }
    }

    C3D_TexFlush(&app->player.cover_tex);
    app->player.cover_tex_loaded = true;
    snprintf(app->player.cover_tex_id, sizeof(app->player.cover_tex_id), "%s", id);
    return true;
}

bool navidrome_init(void) {
    if (s_navi.initialized) {
        return true;
    }
    memset(&s_navi, 0, sizeof(s_navi));
    LightLock_Init(&s_navi.lock);
    LightEvent_Init(&s_navi.event, RESET_ONESHOT);

    s_navi.songs = (TrackInfo*)calloc(MAX_NAVI_SONGS, sizeof(TrackInfo));
    if (s_navi.songs == NULL) {
        return false;
    }

    s32 main_prio = 0x28;
    svcGetThreadPriority(&main_prio, CUR_THREAD_HANDLE);
    s32 worker_prio = main_prio + 1;
    if (worker_prio > 0x3F) {
        worker_prio = 0x3F;
    }

    s_navi.thread = threadCreate(navi_thread_main, NULL,
                                 NAVI_THREAD_STK, worker_prio, -2, false);
    if (s_navi.thread == NULL) {
        free(s_navi.songs);
        s_navi.songs = NULL;
        return false;
    }

    s_navi.initialized = true;
    return true;
}

void navidrome_shutdown(void) {
    if (!s_navi.initialized) {
        return;
    }
    LightLock_Lock(&s_navi.lock);
    s_navi.quit = true;
    s_navi.cancel = true;
    LightLock_Unlock(&s_navi.lock);
    LightEvent_Signal(&s_navi.event);

    if (s_navi.thread != NULL) {
        threadJoin(s_navi.thread, UINT64_MAX);
        threadFree(s_navi.thread);
        s_navi.thread = NULL;
    }

    if (s_navi.cover_rgba != NULL) {
        stbi_image_free(s_navi.cover_rgba);
        s_navi.cover_rgba = NULL;
    }
    if (s_navi.songs != NULL) {
        free(s_navi.songs);
        s_navi.songs = NULL;
    }
    s_navi.initialized = false;
}

bool navidrome_is_configured(const AppConfig* cfg) {
    return (cfg != NULL &&
            cfg->navidrome.server_url[0] != '\0' &&
            cfg->navidrome.username[0] != '\0');
}

void navidrome_build_stream_url(const NavidromeConfig* cfg,
                                const char* track_id,
                                char* out_url,
                                size_t out_size,
                                AudioFormat* out_fmt_hint) {
    if (out_url == NULL || out_size == 0) {
        return;
    }
    out_url[0] = '\0';
    if (cfg == NULL || track_id == NULL || track_id[0] == '\0') {
        return;
    }

    char* id_esc = net_client_url_escape(track_id);
    if (id_esc == NULL) {
        return;
    }

    char extra[256];
    if (cfg->prefer_raw_flac) {
        snprintf(extra, sizeof(extra), "id=%s&format=raw", id_esc);
        if (out_fmt_hint != NULL) {
            *out_fmt_hint = AUDIO_FMT_FLAC;
        }
    } else {
        const char* fmt = (cfg->fallback_transcode_format[0] != '\0')
                              ? cfg->fallback_transcode_format
                              : "mp3";
        snprintf(extra, sizeof(extra), "id=%s&format=%s&maxBitRate=%d",
                 id_esc, fmt, cfg->max_bitrate > 0 ? cfg->max_bitrate : 320);
        if (out_fmt_hint != NULL) {
            *out_fmt_hint = AUDIO_FMT_MP3;
        }
    }
    free(id_esc);

    build_subsonic_url(cfg, "stream", extra, out_url, out_size);
}

void navidrome_request_albums(const AppConfig* cfg) {
    if (!s_navi.initialized || cfg == NULL) {
        return;
    }
    LightLock_Lock(&s_navi.lock);
    s_navi.req_cfg = *cfg;
    s_navi.req_albums = true;
    LightLock_Unlock(&s_navi.lock);
    LightEvent_Signal(&s_navi.event);
}

void navidrome_request_album_songs(const AppConfig* cfg,
                                   const char* album_id,
                                   const char* album_name) {
    if (!s_navi.initialized || cfg == NULL || album_id == NULL) {
        return;
    }
    LightLock_Lock(&s_navi.lock);
    s_navi.req_cfg = *cfg;
    snprintf(s_navi.req_album_id, sizeof(s_navi.req_album_id), "%s", album_id);
    snprintf(s_navi.req_album_name, sizeof(s_navi.req_album_name),
             "%s", album_name != NULL ? album_name : "Álbum");
    s_navi.req_songs = true;
    LightLock_Unlock(&s_navi.lock);
    LightEvent_Signal(&s_navi.event);
}

void navidrome_request_star(const AppConfig* cfg, const char* track_id, bool star) {
    if (!s_navi.initialized || cfg == NULL || track_id == NULL || track_id[0] == '\0') {
        return;
    }
    LightLock_Lock(&s_navi.lock);
    s_navi.req_cfg = *cfg;
    snprintf(s_navi.req_star_id, sizeof(s_navi.req_star_id), "%s", track_id);
    s_navi.req_star_val = star;
    s_navi.req_star = true;
    LightLock_Unlock(&s_navi.lock);
    LightEvent_Signal(&s_navi.event);
}

void navidrome_request_cover(const AppConfig* cfg, const char* cover_id) {
    if (!s_navi.initialized || cfg == NULL || cover_id == NULL || cover_id[0] == '\0') {
        return;
    }
    LightLock_Lock(&s_navi.lock);
    s_navi.req_cfg = *cfg;
    snprintf(s_navi.req_cover_id, sizeof(s_navi.req_cover_id), "%s", cover_id);
    s_navi.req_cover = true;
    LightLock_Unlock(&s_navi.lock);
    LightEvent_Signal(&s_navi.event);
}

void navidrome_cancel_all(void) {
    if (!s_navi.initialized) {
        return;
    }
    LightLock_Lock(&s_navi.lock);
    s_navi.cancel = true;
    s_navi.req_albums = false;
    s_navi.req_songs = false;
    s_navi.req_cover = false;
    LightLock_Unlock(&s_navi.lock);
}

void navidrome_poll_ui(AppState* app) {
    if (!s_navi.initialized || app == NULL) {
        return;
    }

    bool got_albums = false;
    bool got_songs = false;
    bool got_error = false;
    bool got_star = false;
    bool star_ok = false;
    bool star_val = false;
    bool got_cover = false;
    char err_msg[96] = {0};
    u8* cover_rgba = NULL;
    int cover_w = 0, cover_h = 0;
    char cover_id[64] = {0};

    LightLock_Lock(&s_navi.lock);
    if (s_navi.has_albums && app->navi_albums != NULL) {
        memcpy(app->navi_albums, s_navi.albums, sizeof(NavidromeAlbum) * (size_t)s_navi.album_count);
        app->navi_album_count = s_navi.album_count;
        s_navi.has_albums = false;
        got_albums = true;
    }
    if (s_navi.has_songs && app->player.navidrome_tracks != NULL) {
        int n = s_navi.song_count;
        if (n > MAX_NAVI_SONGS) {
            n = MAX_NAVI_SONGS;
        }
        memcpy(app->player.navidrome_tracks, s_navi.songs, sizeof(TrackInfo) * (size_t)n);
        app->player.navidrome_count = n;
        snprintf(app->navi_album_title, sizeof(app->navi_album_title),
                 "%s", s_navi.songs_album_name);
        s_navi.has_songs = false;
        got_songs = true;
    }
    if (s_navi.has_error) {
        snprintf(err_msg, sizeof(err_msg), "%s", s_navi.error_msg);
        s_navi.has_error = false;
        got_error = true;
    }
    if (s_navi.has_star_result) {
        star_ok = s_navi.star_result_ok;
        star_val = s_navi.star_result_val;
        s_navi.has_star_result = false;
        got_star = true;
    }
    if (s_navi.has_cover && s_navi.cover_rgba != NULL) {
        cover_rgba = s_navi.cover_rgba;
        cover_w = s_navi.cover_w;
        cover_h = s_navi.cover_h;
        snprintf(cover_id, sizeof(cover_id), "%s", s_navi.cover_id);
        s_navi.cover_rgba = NULL;
        s_navi.has_cover = false;
        got_cover = true;
    }
    LightLock_Unlock(&s_navi.lock);

    if (got_albums) {
        app->navi_loading = false;
        app->navi_status_msg[0] = '\0';
        app->navi_subview = NAVI_VIEW_ALBUMS;
        app->navi_album_cursor = 0;
        app->ui.list_cursor[SEC_NAVIDROME] = 0;
        app->ui.list_scroll[SEC_NAVIDROME] = 0.0f;
        app->ui.list_scroll_smooth[SEC_NAVIDROME] = 0.0f;
        char msg[64];
        snprintf(msg, sizeof(msg), "Navidrome: %d álbum%s",
                 app->navi_album_count, app->navi_album_count == 1 ? "" : "es");
        app_show_toast(app, msg, false);
    }

    if (got_songs) {
        app->navi_loading = false;
        app->navi_status_msg[0] = '\0';
        app->navi_subview = NAVI_VIEW_SONGS;
        app->ui.list_cursor[SEC_NAVIDROME] = 0;
        app->ui.list_scroll[SEC_NAVIDROME] = 0.0f;
        app->ui.list_scroll_smooth[SEC_NAVIDROME] = 0.0f;
    }

    if (got_error) {
        app->navi_loading = false;
        snprintf(app->navi_status_msg, sizeof(app->navi_status_msg), "%s", err_msg);
        app_show_toast(app, err_msg, true);
    }

    if (got_star) {
        if (star_ok) {
            app_show_toast(app,
                           star_val ? "Navidrome: Favorita guardada"
                                    : "Navidrome: Favorita quitada",
                           false);
        } else {
            app_show_toast(app, "Error al sincronizar favorita", true);
        }
    }

    if (got_cover && cover_rgba != NULL) {
        upload_rgba_to_cover_tex(app, cover_rgba, cover_w, cover_h, cover_id);
        stbi_image_free(cover_rgba);
    }
}
