#include "controls.h"
#include "navidrome.h"
#include "ui_theme.h"

#include <math.h>
#include <stdio.h>

static const char* const s_action_names[ACT_COUNT] = {
    "Play / Pausa",
    "Siguiente pista",
    "Pista anterior",
    "Adelantar 10 s",
    "Retroceder 10 s",
    "Alternar Shuffle",
    "Modo Repeat",
    "Favorita",
    "Modo Bolsillo",
    "Silenciar"
};

static const char* const s_action_short_names[ACT_COUNT] = {
    "Play",
    "Sig.",
    "Ant.",
    "+10s",
    "-10s",
    "Shuf",
    "Rep.",
    "Fav",
    "HOLD",
    "Mute"
};

static const char* const s_trigger_names[TRIG_COUNT] = {
    "L",
    "R",
    "ZL",
    "ZR"
};

static const u32 s_trigger_masks[TRIG_COUNT] = {
    KEY_L,
    KEY_R,
    KEY_ZL,
    KEY_ZR
};

void controls_init_defaults(ControlsConfig* cfg) {
    if (cfg == NULL) {
        return;
    }

    cfg->long_press_ms = DEFAULT_LONG_PRESS_MS;

    cfg->bindings[TRIG_L].short_press  = ACT_PREV_TRACK;
    cfg->bindings[TRIG_L].long_press   = ACT_SEEK_BACK_10S;

    cfg->bindings[TRIG_R].short_press  = ACT_NEXT_TRACK;
    cfg->bindings[TRIG_R].long_press   = ACT_SEEK_FWD_10S;

    cfg->bindings[TRIG_ZL].short_press = ACT_PLAY_PAUSE;
    cfg->bindings[TRIG_ZL].long_press  = ACT_TOGGLE_POCKET_MODE;

    cfg->bindings[TRIG_ZR].short_press = ACT_TOGGLE_STAR;
    cfg->bindings[TRIG_ZR].long_press  = ACT_CYCLE_REPEAT;
}

const char* controls_action_name(MusicAction action) {
    if ((unsigned)action >= (unsigned)ACT_COUNT) {
        return "?";
    }
    return s_action_names[action];
}

const char* controls_action_short_name(MusicAction action) {
    if ((unsigned)action >= (unsigned)ACT_COUNT) {
        return "?";
    }
    return s_action_short_names[action];
}

const char* controls_trigger_name(TriggerId trig) {
    if ((unsigned)trig >= (unsigned)TRIG_COUNT) {
        return "?";
    }
    return s_trigger_names[trig];
}

void controls_cycle_binding(ControlsConfig* cfg, TriggerId trig, bool is_long, int dir) {
    if (cfg == NULL || (unsigned)trig >= (unsigned)TRIG_COUNT) {
        return;
    }

    MusicAction* slot = is_long
                            ? &cfg->bindings[trig].long_press
                            : &cfg->bindings[trig].short_press;
    int next = ((int)(*slot) + dir) % (int)ACT_COUNT;
    if (next < 0) {
        next += (int)ACT_COUNT;
    }
    *slot = (MusicAction)next;
}

void controls_apply_backlight_hook(AppState* app, bool power_off) {
    if (app == NULL || !app->status.gsplcd_ready || !app->pocket_lcd_off_enabled) {
        return;
    }

    if (power_off) {
        GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTH);
    } else {
        GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTH);
    }
    app->lcd_powered_off = power_off;
}

void controls_set_pocket_mode(AppState* app, bool enabled) {
    if (app == NULL) {
        return;
    }

    app->pocket_mode = enabled;

    if (enabled) {
        app_show_toast(app, "HOLD activado", true);
    } else {
        app_show_toast(app, "HOLD desactivado", false);
    }
}

static void show_hold_locked_notice(AppState* app) {
    char msg[64];
    const char* unlock_hint = NULL;

    for (int i = 0; i < TRIG_COUNT; i++) {
        if (app->controls_cfg.bindings[i].long_press == ACT_TOGGLE_POCKET_MODE) {
            snprintf(msg, sizeof(msg), "HOLD activo - manten %s", s_trigger_names[i]);
            unlock_hint = msg;
            break;
        }
        if (app->controls_cfg.bindings[i].short_press == ACT_TOGGLE_POCKET_MODE) {
            snprintf(msg, sizeof(msg), "HOLD activo - pulsa %s", s_trigger_names[i]);
            unlock_hint = msg;
            break;
        }
    }

    app->ui.hold_notice_flash = 0.7f;
    app_show_toast(app, unlock_hint != NULL ? unlock_hint : "HOLD activo", true);
}

static void flash_btn(AppState* app, PlayerButtonId btn) {
    app->ui.pressed_btn = btn;
    app->ui.btn_flash_timer = 0.16f;
}

static void update_triggers(AppState* app, u32 kDown, u32 kHeld, u32 kUp) {
    const u64 now = osGetTime();
    const u64 threshold = app->controls_cfg.long_press_ms;

    for (int i = 0; i < TRIG_COUNT; i++) {
        const u32 mask = s_trigger_masks[i];
        TriggerRuntime* rt = &app->triggers[i];

        if (kDown & mask) {
            rt->held = true;
            rt->long_fired = false;
            rt->press_time_ms = now;
        }

        if (rt->held && (kHeld & mask) && !rt->long_fired) {
            if (now - rt->press_time_ms >= threshold) {
                rt->long_fired = true;
                app_execute_action(app, app->controls_cfg.bindings[i].long_press);
            }
        }

        if ((kUp & mask) || !(kHeld & mask)) {
            if (rt->held && !rt->long_fired && (kUp & mask)) {
                app_execute_action(app, app->controls_cfg.bindings[i].short_press);
            }
            rt->held = false;
            rt->long_fired = false;
        }
    }
}

static void adjust_section_scroll(AppState* app, AppSection sec) {
    const int count = app_get_section_item_count(app, sec);
    if (count <= 0) {
        app->ui.list_cursor[sec] = 0;
        app->ui.list_scroll[sec] = 0.0f;
        return;
    }

    if (app->ui.list_cursor[sec] < 0) {
        app->ui.list_cursor[sec] = 0;
    } else if (app->ui.list_cursor[sec] >= count) {
        app->ui.list_cursor[sec] = count - 1;
    }

    const int visible = 6;
    float target = app->ui.list_scroll[sec];
    if ((float)app->ui.list_cursor[sec] < target) {
        target = (float)app->ui.list_cursor[sec];
    } else if ((float)app->ui.list_cursor[sec] >= target + (float)visible) {
        target = (float)(app->ui.list_cursor[sec] - visible + 1);
    }
    if (target < 0.0f) {
        target = 0.0f;
    }
    app->ui.list_scroll[sec] = target;
}

static void trigger_navi_refresh(AppState* app) {
    if (!navidrome_is_configured(&app->config)) {
        app->navi_loading = false;
        snprintf(app->navi_status_msg, sizeof(app->navi_status_msg),
                 "%s", "Configura navidrome en config.json");
        return;
    }
    if (!app->status.wifi_connected) {
        app->navi_loading = false;
        snprintf(app->navi_status_msg, sizeof(app->navi_status_msg),
                 "%s", "Sin conexión Wi-Fi");
        return;
    }
    app->navi_loading = true;
    app->navi_status_msg[0] = '\0';
    navidrome_request_albums(&app->config);
}

static void switch_section(AppState* app, AppSection sec) {
    if ((unsigned)sec >= (unsigned)SEC_COUNT) {
        return;
    }
    app->ui.section = sec;
    if (sec == SEC_MUSIC || sec == SEC_NAVIDROME) {
        adjust_section_scroll(app, sec);
    }
    if (sec == SEC_NAVIDROME && app->navi_album_count == 0 && !app->navi_loading) {
        trigger_navi_refresh(app);
    }
}

static void cycle_section(AppState* app, int dir) {
    int next = ((int)app->ui.section + dir) % (int)SEC_COUNT;
    if (next < 0) {
        next += (int)SEC_COUNT;
    }
    switch_section(app, (AppSection)next);
}

static void handle_touch_input(AppState* app, touchPosition touch, bool touch_down) {
    if (!touch_down) {
        return;
    }

    const float tx = (float)touch.px;
    const float ty = (float)touch.py;

    /* Barra superior de pestañas */
    if (ty <= UI_TABBAR_H) {
        const float tab_w = BOTTOM_SCREEN_WIDTH / (float)SEC_COUNT;
        int tab_idx = (int)(tx / tab_w);
        if (tab_idx >= 0 && tab_idx < (int)SEC_COUNT) {
            AppSection target = (AppSection)tab_idx;
            if (target == app->ui.section &&
                (target == SEC_MUSIC || target == SEC_NAVIDROME)) {
                app->ui.music_subview = (app->ui.music_subview == MUSIC_VIEW_NOW_PLAYING)
                                            ? MUSIC_VIEW_LIST
                                            : MUSIC_VIEW_NOW_PLAYING;
            } else {
                switch_section(app, target);
            }
        }
        return;
    }

    if (ty >= UI_FOOTER_Y) {
        return;
    }

    /* Panel contextual según pestaña activa */
    if (app->ui.section == SEC_MUSIC || app->ui.section == SEC_NAVIDROME) {
        /* 1. Rueda metálica */
        float dx = tx - UI_WHEEL_CX;
        float dy = ty - UI_WHEEL_CY;
        float dist2 = dx * dx + dy * dy;

        if (dist2 <= UI_WHEEL_INNER_R * UI_WHEEL_INNER_R) {
            flash_btn(app, BTN_PLAY_PAUSE);
            app_execute_action(app, ACT_PLAY_PAUSE);
            return;
        }

        if (dist2 <= UI_WHEEL_OUTER_R * UI_WHEEL_OUTER_R) {
            if (fabsf(dx) >= fabsf(dy)) {
                if (dx < 0.0f) {
                    flash_btn(app, BTN_PREV);
                    app_execute_action(app, ACT_PREV_TRACK);
                } else {
                    flash_btn(app, BTN_NEXT);
                    app_execute_action(app, ACT_NEXT_TRACK);
                }
            } else {
                if (dy < 0.0f) {
                    flash_btn(app, BTN_SHUFFLE);
                    app_execute_action(app, ACT_TOGGLE_SHUFFLE);
                } else {
                    flash_btn(app, BTN_REPEAT);
                    app_execute_action(app, ACT_CYCLE_REPEAT);
                }
            }
            return;
        }

        /* 2. Botones laterales */
        if (tx >= UI_SIDE_BTN_X && tx <= UI_SIDE_BTN_X + UI_SIDE_BTN_W) {
            for (int row = 0; row < 5; row++) {
                float by = UI_SIDE_BTN_Y0 + (float)row * (UI_SIDE_BTN_H + UI_SIDE_BTN_GAP);
                if (ty >= by && ty <= by + UI_SIDE_BTN_H) {
                    switch (row) {
                        case 0:
                            flash_btn(app, BTN_SHUFFLE);
                            app_execute_action(app, ACT_TOGGLE_SHUFFLE);
                            break;
                        case 1:
                            flash_btn(app, BTN_REPEAT);
                            app_execute_action(app, ACT_CYCLE_REPEAT);
                            break;
                        case 2:
                            flash_btn(app, BTN_STAR);
                            app_execute_action(app, ACT_TOGGLE_STAR);
                            break;
                        case 3:
                            flash_btn(app, BTN_HOLD);
                            app_execute_action(app, ACT_TOGGLE_POCKET_MODE);
                            break;
                        case 4:
                            flash_btn(app, BTN_TOGGLE_VIEW);
                            app->ui.music_subview =
                                (app->ui.music_subview == MUSIC_VIEW_NOW_PLAYING)
                                    ? MUSIC_VIEW_LIST
                                    : MUSIC_VIEW_NOW_PLAYING;
                            app_show_toast(app,
                                           app->ui.music_subview == MUSIC_VIEW_LIST
                                               ? "Vista: Lista"
                                               : "Vista: Reproductor",
                                           false);
                            break;
                        default:
                            break;
                    }
                    return;
                }
            }
        }
        return;
    }

    if (app->ui.section == SEC_SETTINGS) {
        /* Selector táctil de los 8 temas de color */
        if (ty >= UI_THEME_SWATCH_Y && ty <= UI_THEME_SWATCH_Y + UI_THEME_SWATCH_H) {
            for (int i = 0; i < (int)THEME_COUNT; i++) {
                float sx = UI_THEME_SWATCH_X0 +
                           (float)i * (UI_THEME_SWATCH_W + UI_THEME_SWATCH_GAP);
                if (tx >= sx && tx <= sx + UI_THEME_SWATCH_W) {
                    app->settings.theme_id = (ThemeId)i;
                    app->settings.cursor_row = 0;
                    config_save(app);
                    const UiThemePalette* t = ui_theme_get(app->settings.theme_id);
                    char msg[64];
                    snprintf(msg, sizeof(msg), "Tema: %s", t->name);
                    app_show_toast(app, msg, false);
                    return;
                }
            }
        }

        /* Matriz 4x2 de remapeo de gatillos */
        for (int trig = 0; trig < TRIG_COUNT; trig++) {
            float ry = UI_SET_Y0 + (float)trig * (UI_SET_ROW_H + UI_SET_ROW_GAP);
            if (ty >= ry && ty <= ry + UI_SET_ROW_H) {
                if (tx >= UI_SET_X_SHORT && tx <= UI_SET_X_SHORT + UI_SET_COL_W) {
                    app->settings.cursor_row = 1 + trig * 2;
                    controls_cycle_binding(&app->controls_cfg, (TriggerId)trig, false, 1);
                    config_save(app);
                    char msg[64];
                    snprintf(msg, sizeof(msg), "%s corta: %s",
                             s_trigger_names[trig],
                             controls_action_name(app->controls_cfg.bindings[trig].short_press));
                    app_show_toast(app, msg, false);
                    return;
                }
                if (tx >= UI_SET_X_LONG && tx <= UI_SET_X_LONG + UI_SET_COL_W) {
                    app->settings.cursor_row = 1 + trig * 2 + 1;
                    controls_cycle_binding(&app->controls_cfg, (TriggerId)trig, true, 1);
                    config_save(app);
                    char msg[64];
                    snprintf(msg, sizeof(msg), "%s larga: %s",
                             s_trigger_names[trig],
                             controls_action_name(app->controls_cfg.bindings[trig].long_press));
                    app_show_toast(app, msg, false);
                    return;
                }
            }
        }
        return;
    }

    /* Secciones de vista previa: Fotos / Video / Cámara */
    if (app->ui.section == SEC_PHOTOS) {
        app_show_toast(app, "Visor de fotos (Fase 2)", false);
    } else if (app->ui.section == SEC_VIDEO) {
        app_show_toast(app, "Video H.264 MVD (Fase 2)", false);
    } else if (app->ui.section == SEC_CAMERA) {
        app_show_toast(app, "Captura CAMU (Fase 2)", false);
    }
}

static void cycle_theme(AppState* app, int dir) {
    int next = ((int)app->settings.theme_id + dir) % (int)THEME_COUNT;
    if (next < 0) {
        next += (int)THEME_COUNT;
    }
    app->settings.theme_id = (ThemeId)next;
    config_save(app);
    const UiThemePalette* t = ui_theme_get(app->settings.theme_id);
    char msg[64];
    snprintf(msg, sizeof(msg), "Tema: %s", t->name);
    app_show_toast(app, msg, false);
}

static void handle_physical_navigation(AppState* app, u32 kDown, u32 kHeld,
                                       const circlePosition* cpad, float dt) {
    static float repeat_timer_y = 0.0f;
    static float repeat_timer_x = 0.0f;
    static int last_dy = 0;
    static int last_dx = 0;

    /* Dirección vertical combinada (Cruceta o Circle Pad) */
    int held_dy = 0;
    if ((kHeld & KEY_DUP) || cpad->dy > 85) {
        held_dy = -1;
    } else if ((kHeld & KEY_DDOWN) || cpad->dy < -85) {
        held_dy = 1;
    }

    int nav_dy = 0;
    if (kDown & KEY_DUP) {
        nav_dy = -1;
        repeat_timer_y = 0.28f;
    } else if (kDown & KEY_DDOWN) {
        nav_dy = 1;
        repeat_timer_y = 0.28f;
    } else if (held_dy != 0) {
        if (held_dy != last_dy) {
            nav_dy = held_dy;
            repeat_timer_y = 0.28f;
        } else {
            repeat_timer_y -= dt;
            if (repeat_timer_y <= 0.0f) {
                nav_dy = held_dy;
                repeat_timer_y = 0.11f;
            }
        }
    } else {
        repeat_timer_y = 0.0f;
    }

    /* Dirección horizontal combinada (Cruceta o Circle Pad) */
    int held_dx = 0;
    if ((kHeld & KEY_DLEFT) || cpad->dx < -85) {
        held_dx = -1;
    } else if ((kHeld & KEY_DRIGHT) || cpad->dx > 85) {
        held_dx = 1;
    }

    int nav_dx_fresh = 0;
    int nav_dx_repeat = 0;
    if (kDown & KEY_DLEFT) {
        nav_dx_fresh = -1;
        nav_dx_repeat = -1;
        repeat_timer_x = 0.28f;
    } else if (kDown & KEY_DRIGHT) {
        nav_dx_fresh = 1;
        nav_dx_repeat = 1;
        repeat_timer_x = 0.28f;
    } else if (held_dx != 0) {
        if (held_dx != last_dx) {
            nav_dx_fresh = held_dx;
            nav_dx_repeat = held_dx;
            repeat_timer_x = 0.28f;
        } else {
            repeat_timer_x -= dt;
            if (repeat_timer_x <= 0.0f) {
                nav_dx_repeat = held_dx;
                repeat_timer_x = 0.11f;
            }
        }
    } else {
        repeat_timer_x = 0.0f;
    }

    last_dy = held_dy;
    last_dx = held_dx;

    /* Cambio rápido de pestañas con X / Y */
    if (kDown & KEY_X) {
        cycle_section(app, 1);
        return;
    }
    if (kDown & KEY_Y) {
        cycle_section(app, -1);
        return;
    }

    const AppSection sec = app->ui.section;

    if (sec == SEC_SETTINGS) {
        const int max_rows = 1 + TRIG_COUNT * 2;
        if (nav_dy != 0) {
            app->settings.cursor_row = (app->settings.cursor_row + nav_dy + max_rows) % max_rows;
        }
        if (nav_dx_repeat != 0 || (kDown & KEY_A)) {
            int dir = (nav_dx_repeat < 0) ? -1 : 1;
            if (app->settings.cursor_row == 0) {
                cycle_theme(app, dir);
            } else {
                int idx = app->settings.cursor_row - 1;
                TriggerId trig = (TriggerId)(idx / 2);
                bool is_long = (idx % 2) != 0;
                controls_cycle_binding(&app->controls_cfg, trig, is_long, dir);
                config_save(app);
                char msg[64];
                MusicAction act = is_long
                                      ? app->controls_cfg.bindings[trig].long_press
                                      : app->controls_cfg.bindings[trig].short_press;
                snprintf(msg, sizeof(msg), "%s %s: %s",
                         s_trigger_names[trig],
                         is_long ? "larga" : "corta",
                         controls_action_name(act));
                app_show_toast(app, msg, false);
            }
        }
        if (kDown & KEY_B) {
            switch_section(app, SEC_MUSIC);
        }
        return;
    }

    if (nav_dx_fresh != 0) {
        cycle_section(app, nav_dx_fresh);
        return;
    }

    if (sec == SEC_MUSIC || sec == SEC_NAVIDROME) {
        if (kDown & KEY_SELECT) {
            if (sec == SEC_MUSIC) {
                app_rescan_library(app);
            } else {
                trigger_navi_refresh(app);
            }
            return;
        }
        if (nav_dy != 0) {
            if (sec == SEC_MUSIC && app->ui.music_subview == MUSIC_VIEW_NOW_PLAYING) {
                app->ui.music_subview = MUSIC_VIEW_LIST;
            }
            app->ui.list_cursor[sec] += nav_dy;
            adjust_section_scroll(app, sec);
        }
        if (kDown & KEY_A) {
            if (sec == SEC_NAVIDROME) {
                if (!navidrome_is_configured(&app->config)) {
                    app_show_toast(app, "Configura navidrome en config.json", true);
                    return;
                }
                if (!app->status.wifi_connected) {
                    app_show_toast(app, "Sin conexión Wi-Fi", true);
                    return;
                }
                if (app->navi_loading) {
                    return;
                }
                if (app->navi_subview == NAVI_VIEW_ALBUMS) {
                    int idx = app->ui.list_cursor[SEC_NAVIDROME];
                    if (idx >= 0 && idx < app->navi_album_count) {
                        app->navi_album_cursor = idx;
                        app->navi_loading = true;
                        navidrome_request_album_songs(&app->config,
                                                      app->navi_albums[idx].id,
                                                      app->navi_albums[idx].title);
                    }
                } else {
                    int idx = app->ui.list_cursor[SEC_NAVIDROME];
                    if (idx >= 0 && idx < app->player.navidrome_count) {
                        app_select_track(app, idx);
                        app->ui.section = SEC_MUSIC;
                        app->ui.music_subview = MUSIC_VIEW_NOW_PLAYING;
                    }
                }
                return;
            }
            if (app->player.track_count <= 0) {
                app_show_toast(app, "Sin pistas en SD (SELECT re-escanea)", false);
                return;
            }
            if (app->ui.music_subview == MUSIC_VIEW_LIST) {
                app_select_track(app, app->ui.list_cursor[sec]);
                app->ui.music_subview = MUSIC_VIEW_NOW_PLAYING;
            } else {
                app_execute_action(app, ACT_PLAY_PAUSE);
            }
        }
        if (kDown & KEY_B) {
            if (sec == SEC_NAVIDROME) {
                if (app->navi_subview == NAVI_VIEW_SONGS) {
                    app->navi_subview = NAVI_VIEW_ALBUMS;
                    app->ui.list_cursor[SEC_NAVIDROME] = app->navi_album_cursor;
                    adjust_section_scroll(app, SEC_NAVIDROME);
                } else {
                    switch_section(app, SEC_MUSIC);
                }
            } else {
                app->ui.music_subview = (app->ui.music_subview == MUSIC_VIEW_NOW_PLAYING)
                                            ? MUSIC_VIEW_LIST
                                            : MUSIC_VIEW_NOW_PLAYING;
            }
        }
        return;
    }

    /* Listas genéricas: Fotos / Video / Cámara */
    if (nav_dy != 0) {
        app->ui.list_cursor[sec] += nav_dy;
        adjust_section_scroll(app, sec);
    }
    if (kDown & KEY_A) {
        if (sec == SEC_PHOTOS) {
            app_show_toast(app, "Visor de fotos (Fase 2)", false);
        } else if (sec == SEC_VIDEO) {
            app_show_toast(app, "Video H.264 MVD (Fase 2)", false);
        } else if (sec == SEC_CAMERA) {
            app_show_toast(app, "Captura CAMU (Fase 2)", false);
        }
    }
    if (kDown & KEY_B) {
        switch_section(app, SEC_MUSIC);
    }
}

void controls_update(AppState* app, float dt) {
    if (app == NULL) {
        return;
    }

    if (app->ui.btn_flash_timer > 0.0f) {
        app->ui.btn_flash_timer -= dt;
        if (app->ui.btn_flash_timer <= 0.0f) {
            app->ui.btn_flash_timer = 0.0f;
            app->ui.pressed_btn = BTN_NONE;
        }
    }
    if (app->ui.hold_notice_flash > 0.0f) {
        app->ui.hold_notice_flash -= dt;
        if (app->ui.hold_notice_flash < 0.0f) {
            app->ui.hold_notice_flash = 0.0f;
        }
    }

    hidScanInput();
    const u32 kDown = hidKeysDown();
    const u32 kHeld = hidKeysHeld();
    const u32 kUp   = hidKeysUp();

    /* Salida limpia disponible siempre */
    if (kDown & KEY_START) {
        app->running = false;
        return;
    }

    /* Los 4 gatillos permanecen activos incluso con HOLD / Modo Bolsillo */
    update_triggers(app, kDown, kHeld, kUp);

    touchPosition touch;
    hidTouchRead(&touch);
    const bool touch_down = (kDown & KEY_TOUCH) != 0;

    circlePosition cpad;
    hidCircleRead(&cpad);

    if (app->pocket_mode) {
        const u32 front_mask = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_SELECT |
                               KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT |
                               KEY_CPAD_UP | KEY_CPAD_DOWN |
                               KEY_CPAD_LEFT | KEY_CPAD_RIGHT;
        if ((kDown & front_mask) || touch_down) {
            show_hold_locked_notice(app);
        }
        return;
    }

    handle_touch_input(app, touch, touch_down);
    handle_physical_navigation(app, kDown, kHeld, &cpad, dt);
}
