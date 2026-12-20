#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>

#define CONFIG_DIR_ROOT    "sdmc:/3ds"
#define CONFIG_DIR_APP     "sdmc:/3ds/3MediaDS"
#define CONFIG_DIR_CACHE   "sdmc:/3ds/3MediaDS/cache"
#define CONFIG_DIR_COVERS  "sdmc:/3ds/3MediaDS/cache/covers"
#define CONFIG_PATH        "sdmc:/3ds/3MediaDS/config.json"

struct AppState;

typedef struct {
    char server_url[256];
    char username[64];
    char password_or_token[128];
    bool prefer_raw_flac;
    char fallback_transcode_format[16];
    int  max_bitrate;
    bool allow_insecure_tls;
} NavidromeConfig;

typedef struct {
    char            music_dir[256];
    bool            allow_lid_closed_audio;
    bool            hold_enabled_by_default;
    int             pause_sleep_timeout_sec; /* 120 por defecto; 0 = no dormir con pista cargada */
    NavidromeConfig navidrome;
} AppConfig;

void config_init_defaults(AppConfig* cfg);
bool config_load(struct AppState* app);
bool config_save(const struct AppState* app);

#endif /* CONFIG_H */
