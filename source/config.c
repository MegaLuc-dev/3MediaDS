#include "config.h"
#include "app_state.h"
#include "controls.h"

#include "cJSON.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    MusicAction action;
    const char* key;
} ActionKeyMap;

static const ActionKeyMap s_action_keys[ACT_COUNT] = {
    {ACT_PLAY_PAUSE,         "toggle_play_pause"},
    {ACT_NEXT_TRACK,         "next_track"},
    {ACT_PREV_TRACK,         "prev_track"},
    {ACT_SEEK_FWD_10S,       "seek_forward_10s"},
    {ACT_SEEK_BACK_10S,      "seek_back_10s"},
    {ACT_TOGGLE_SHUFFLE,     "toggle_shuffle"},
    {ACT_CYCLE_REPEAT,       "cycle_repeat"},
    {ACT_TOGGLE_STAR,        "toggle_favorite"},
    {ACT_TOGGLE_POCKET_MODE, "toggle_pocket_mode"},
    {ACT_MUTE,               "toggle_mute"}
};

static const char* action_to_key(MusicAction act) {
    for (int i = 0; i < ACT_COUNT; i++) {
        if (s_action_keys[i].action == act) {
            return s_action_keys[i].key;
        }
    }
    return "toggle_play_pause";
}

static bool key_to_action(const char* key, MusicAction* out) {
    if (key == NULL || out == NULL) {
        return false;
    }
    if (strcmp(key, "cycle_shuffle_repeat") == 0) {
        *out = ACT_CYCLE_REPEAT;
        return true;
    }
    for (int i = 0; i < ACT_COUNT; i++) {
        if (strcmp(s_action_keys[i].key, key) == 0) {
            *out = s_action_keys[i].action;
            return true;
        }
    }
    return false;
}

static void ensure_config_dirs(void) {
    if (mkdir(CONFIG_DIR_ROOT, 0777) != 0 && errno != EEXIST) {
        /* Continuar en modo degradado si la SD no permite crear directorios */
    }
    if (mkdir(CONFIG_DIR_APP, 0777) != 0 && errno != EEXIST) {
        /* Continuar en modo degradado */
    }
}

static char* read_entire_file(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long size = ftell(f);
    if (size < 0 || size > 1024 * 1024) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    char* buf = (char*)malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }

    size_t read_n = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[read_n] = '\0';
    return buf;
}

void config_init_defaults(AppConfig* cfg) {
    if (cfg == NULL) {
        return;
    }
    snprintf(cfg->music_dir, sizeof(cfg->music_dir), "%s", DEFAULT_MUSIC_DIR);
    cfg->allow_lid_closed_audio = true;
    cfg->hold_enabled_by_default = true;
    cfg->pause_sleep_timeout_sec = 120;

    memset(&cfg->navidrome, 0, sizeof(cfg->navidrome));
    cfg->navidrome.prefer_raw_flac = true;
    snprintf(cfg->navidrome.fallback_transcode_format,
             sizeof(cfg->navidrome.fallback_transcode_format), "%s", "mp3");
    cfg->navidrome.max_bitrate = 320;
    cfg->navidrome.allow_insecure_tls = false;
}

static void load_trigger_binding(const cJSON* controls_obj, const char* trig_key,
                                 TriggerBinding* binding) {
    const cJSON* obj = cJSON_GetObjectItemCaseSensitive(controls_obj, trig_key);
    if (!cJSON_IsObject(obj)) {
        return;
    }

    const cJSON* sp = cJSON_GetObjectItemCaseSensitive(obj, "short_press");
    if (cJSON_IsString(sp) && sp->valuestring != NULL) {
        MusicAction act;
        if (key_to_action(sp->valuestring, &act)) {
            binding->short_press = act;
        }
    }

    const cJSON* lp = cJSON_GetObjectItemCaseSensitive(obj, "long_press");
    if (cJSON_IsString(lp) && lp->valuestring != NULL) {
        MusicAction act;
        if (key_to_action(lp->valuestring, &act)) {
            binding->long_press = act;
        }
    }
}

bool config_load(AppState* app) {
    if (app == NULL) {
        return false;
    }

    ensure_config_dirs();
    config_init_defaults(&app->config);
    controls_init_defaults(&app->controls_cfg);
    app->settings.theme_id = THEME_BLUE;

    char* text = read_entire_file(CONFIG_PATH);
    if (text == NULL) {
        /* Crear plantilla inicial segura si todavía no existe */
        config_save(app);
        return false;
    }

    cJSON* root = cJSON_Parse(text);
    free(text);
    if (root == NULL) {
        return false;
    }

    const cJSON* theme = cJSON_GetObjectItemCaseSensitive(root, "theme");
    if (cJSON_IsString(theme) && theme->valuestring != NULL) {
        app->settings.theme_id = ui_theme_from_key(theme->valuestring);
    }

    const cJSON* music_dir = cJSON_GetObjectItemCaseSensitive(root, "music_dir");
    if (cJSON_IsString(music_dir) && music_dir->valuestring != NULL &&
        music_dir->valuestring[0] != '\0') {
        snprintf(app->config.music_dir, sizeof(app->config.music_dir),
                 "%s", music_dir->valuestring);
    }

    const cJSON* nav = cJSON_GetObjectItemCaseSensitive(root, "navidrome");
    if (cJSON_IsObject(nav)) {
        const cJSON* url = cJSON_GetObjectItemCaseSensitive(nav, "server_url");
        if (cJSON_IsString(url) && url->valuestring != NULL) {
            snprintf(app->config.navidrome.server_url,
                     sizeof(app->config.navidrome.server_url),
                     "%s", url->valuestring);
            size_t n = strlen(app->config.navidrome.server_url);
            while (n > 0 && app->config.navidrome.server_url[n - 1] == '/') {
                app->config.navidrome.server_url[--n] = '\0';
            }
        }
        const cJSON* user = cJSON_GetObjectItemCaseSensitive(nav, "username");
        if (cJSON_IsString(user) && user->valuestring != NULL) {
            snprintf(app->config.navidrome.username,
                     sizeof(app->config.navidrome.username),
                     "%s", user->valuestring);
        }
        const cJSON* pass = cJSON_GetObjectItemCaseSensitive(nav, "password_or_token");
        if (cJSON_IsString(pass) && pass->valuestring != NULL) {
            snprintf(app->config.navidrome.password_or_token,
                     sizeof(app->config.navidrome.password_or_token),
                     "%s", pass->valuestring);
        }
        const cJSON* raw = cJSON_GetObjectItemCaseSensitive(nav, "prefer_raw_flac");
        if (cJSON_IsBool(raw)) {
            app->config.navidrome.prefer_raw_flac = cJSON_IsTrue(raw);
        }
        const cJSON* fmt = cJSON_GetObjectItemCaseSensitive(nav, "fallback_transcode_format");
        if (cJSON_IsString(fmt) && fmt->valuestring != NULL && fmt->valuestring[0] != '\0') {
            snprintf(app->config.navidrome.fallback_transcode_format,
                     sizeof(app->config.navidrome.fallback_transcode_format),
                     "%s", fmt->valuestring);
        }
        const cJSON* mbr = cJSON_GetObjectItemCaseSensitive(nav, "max_bitrate");
        if (cJSON_IsNumber(mbr)) {
            int br = (int)mbr->valuedouble;
            if (br < 32) {
                br = 32;
            } else if (br > 1411) {
                br = 1411;
            }
            app->config.navidrome.max_bitrate = br;
        }
        const cJSON* tls = cJSON_GetObjectItemCaseSensitive(nav, "allow_insecure_tls");
        if (cJSON_IsBool(tls)) {
            app->config.navidrome.allow_insecure_tls = cJSON_IsTrue(tls);
        }
    }

    const cJSON* controls = cJSON_GetObjectItemCaseSensitive(root, "controls");
    if (cJSON_IsObject(controls)) {
        const cJSON* lpms = cJSON_GetObjectItemCaseSensitive(controls, "long_press_ms");
        if (cJSON_IsNumber(lpms) && lpms->valuedouble >= 150.0 && lpms->valuedouble <= 2000.0) {
            app->controls_cfg.long_press_ms = (u64)lpms->valuedouble;
        }
        load_trigger_binding(controls, "L",  &app->controls_cfg.bindings[TRIG_L]);
        load_trigger_binding(controls, "R",  &app->controls_cfg.bindings[TRIG_R]);
        load_trigger_binding(controls, "ZL", &app->controls_cfg.bindings[TRIG_ZL]);
        load_trigger_binding(controls, "ZR", &app->controls_cfg.bindings[TRIG_ZR]);
    }

    const cJSON* pocket = cJSON_GetObjectItemCaseSensitive(root, "pocket_mode");
    if (cJSON_IsObject(pocket)) {
        const cJSON* lid = cJSON_GetObjectItemCaseSensitive(pocket, "allow_lid_closed_audio");
        if (cJSON_IsBool(lid)) {
            app->config.allow_lid_closed_audio = cJSON_IsTrue(lid);
        }
        const cJSON* hold_def = cJSON_GetObjectItemCaseSensitive(pocket, "hold_enabled_by_default");
        if (cJSON_IsBool(hold_def)) {
            app->config.hold_enabled_by_default = cJSON_IsTrue(hold_def);
        }
        const cJSON* timeout = cJSON_GetObjectItemCaseSensitive(pocket, "pause_sleep_timeout_sec");
        if (cJSON_IsNumber(timeout)) {
            int val = (int)timeout->valuedouble;
            if (val < 0) {
                val = 0;
            } else if (val > 86400) {
                val = 86400;
            }
            app->config.pause_sleep_timeout_sec = val;
        }
    }

    cJSON_Delete(root);
    return true;
}

static cJSON* build_default_navidrome_obj(void) {
    cJSON* nav = cJSON_CreateObject();
    if (nav == NULL) {
        return NULL;
    }
    cJSON_AddStringToObject(nav, "server_url", "");
    cJSON_AddStringToObject(nav, "username", "");
    cJSON_AddStringToObject(nav, "password_or_token", "");
    cJSON_AddBoolToObject(nav, "prefer_raw_flac", true);
    cJSON_AddStringToObject(nav, "fallback_transcode_format", "mp3");
    cJSON_AddNumberToObject(nav, "max_bitrate", 320);
    cJSON_AddBoolToObject(nav, "allow_insecure_tls", false);
    return nav;
}

static cJSON* build_trigger_obj(const TriggerBinding* b) {
    cJSON* obj = cJSON_CreateObject();
    if (obj == NULL) {
        return NULL;
    }
    cJSON_AddStringToObject(obj, "short_press", action_to_key(b->short_press));
    cJSON_AddStringToObject(obj, "long_press", action_to_key(b->long_press));
    return obj;
}

bool config_save(const AppState* app) {
    if (app == NULL) {
        return false;
    }

    ensure_config_dirs();

    /* Preservar intacta la sección navidrome si el usuario ya la configuró */
    cJSON* nav_obj = NULL;
    char* existing_text = read_entire_file(CONFIG_PATH);
    if (existing_text != NULL) {
        cJSON* existing_root = cJSON_Parse(existing_text);
        free(existing_text);
        if (existing_root != NULL) {
            cJSON* detached = cJSON_DetachItemFromObjectCaseSensitive(existing_root, "navidrome");
            if (cJSON_IsObject(detached)) {
                nav_obj = detached;
            } else if (detached != NULL) {
                cJSON_Delete(detached);
            }
            cJSON_Delete(existing_root);
        }
    }
    if (nav_obj == NULL) {
        nav_obj = build_default_navidrome_obj();
    }

    cJSON* root = cJSON_CreateObject();
    if (root == NULL) {
        cJSON_Delete(nav_obj);
        return false;
    }

    const UiThemePalette* theme = ui_theme_get(app->settings.theme_id);
    cJSON_AddStringToObject(root, "theme", theme->key);
    cJSON_AddStringToObject(root, "music_dir", app->config.music_dir);

    if (nav_obj != NULL) {
        cJSON_AddItemToObject(root, "navidrome", nav_obj);
    }

    cJSON* controls = cJSON_CreateObject();
    if (controls != NULL) {
        cJSON_AddNumberToObject(controls, "long_press_ms", (double)app->controls_cfg.long_press_ms);
        cJSON* tl = build_trigger_obj(&app->controls_cfg.bindings[TRIG_L]);
        cJSON* tr = build_trigger_obj(&app->controls_cfg.bindings[TRIG_R]);
        cJSON* tzl = build_trigger_obj(&app->controls_cfg.bindings[TRIG_ZL]);
        cJSON* tzr = build_trigger_obj(&app->controls_cfg.bindings[TRIG_ZR]);
        if (tl != NULL) cJSON_AddItemToObject(controls, "L", tl);
        if (tr != NULL) cJSON_AddItemToObject(controls, "R", tr);
        if (tzl != NULL) cJSON_AddItemToObject(controls, "ZL", tzl);
        if (tzr != NULL) cJSON_AddItemToObject(controls, "ZR", tzr);
        cJSON_AddItemToObject(root, "controls", controls);
    }

    cJSON* pocket = cJSON_CreateObject();
    if (pocket != NULL) {
        cJSON_AddBoolToObject(pocket, "allow_lid_closed_audio", app->config.allow_lid_closed_audio);
        cJSON_AddBoolToObject(pocket, "hold_enabled_by_default", app->config.hold_enabled_by_default);
        cJSON_AddNumberToObject(pocket, "pause_sleep_timeout_sec", (double)app->config.pause_sleep_timeout_sec);
        cJSON_AddItemToObject(root, "pocket_mode", pocket);
    }

    char* printed = cJSON_Print(root);
    cJSON_Delete(root);
    if (printed == NULL) {
        return false;
    }

    const size_t len = strlen(printed);
    const char* tmp_path = CONFIG_PATH ".tmp";
    bool ok = false;

    FILE* f = fopen(tmp_path, "wb");
    if (f != NULL) {
        size_t written = fwrite(printed, 1, len, f);
        int close_rc = fclose(f);
        if (written == len && close_rc == 0) {
            remove(CONFIG_PATH);
            if (rename(tmp_path, CONFIG_PATH) == 0) {
                ok = true;
            }
        }
        if (!ok) {
            remove(tmp_path);
        }
    }

    if (!ok) {
        f = fopen(CONFIG_PATH, "wb");
        if (f != NULL) {
            size_t written = fwrite(printed, 1, len, f);
            int close_rc = fclose(f);
            ok = (written == len && close_rc == 0);
        }
    }

    cJSON_free(printed);
    return ok;
}
