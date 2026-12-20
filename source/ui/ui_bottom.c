#include "app_state.h"
#include "controls.h"
#include "ui_theme.h"

#include <stdio.h>

static void draw_tab_bar(const AppState* app, const UiThemePalette* theme) {
    static const char* const tab_labels[SEC_COUNT] = {
        "Música", "Navi", "Fotos", "Video", "Cám.", "Ajustes"
    };

    const float tab_w = BOTTOM_SCREEN_WIDTH / (float)SEC_COUNT;
    for (int i = 0; i < (int)SEC_COUNT; i++) {
        float tx = (float)i * tab_w;
        bool active = ((int)app->ui.section == i);
        if (active) {
            ui_draw_glossy_bar(tx, 0.0f, tab_w, UI_TABBAR_H, 0.60f,
                               theme->accent, theme->accent_dark);
            C2D_DrawRectSolid(tx + 2.0f, UI_TABBAR_H - 2.0f, 0.64f,
                              tab_w - 4.0f, 2.0f, theme->accent_hi);
        } else {
            ui_draw_bevel_panel(tx, 0.0f, tab_w, UI_TABBAR_H, 0.55f,
                                C2D_Color32(0x2B, 0x33, 0x42, 0xFF),
                                C2D_Color32(0x17, 0x1C, 0x26, 0xFF));
        }

        ui_draw_text(app->text_buf, tab_labels[i],
                     tx + tab_w * 0.5f, 7.0f, 0.65f,
                     0.40f, active ? UI_COL_TEXT : UI_COL_TEXT_DIM,
                     C2D_AlignCenter);
    }
}

static void draw_control_wheel(const AppState* app, const UiThemePalette* theme) {
    const float cx = UI_WHEEL_CX;
    const float cy = UI_WHEEL_CY;
    const float r_out = UI_WHEEL_OUTER_R;
    const float r_in = UI_WHEEL_INNER_R;
    const PlayerButtonId pressed = app->ui.pressed_btn;

    /* Halo sutil del tema cuando está reproduciendo */
    if (app->player.playing) {
        C2D_DrawCircleSolid(cx, cy, 0.12f, r_out + 5.0f, theme->accent_soft);
    }

    /* Sombra proyectada */
    C2D_DrawCircleSolid(cx, cy + 3.0f, 0.14f, r_out + 2.0f, C2D_Color32(0x00, 0x00, 0x00, 0x80));

    /* Bisel cromado exterior */
    C2D_DrawCircleSolid(cx, cy, 0.16f, r_out + 2.0f, UI_COL_CHROME_HI);
    C2D_DrawCircleSolid(cx, cy, 0.18f, r_out, UI_COL_CHROME_DARK);

    /* Anillo metálico principal */
    C2D_DrawCircleSolid(cx, cy, 0.20f, r_out - 2.0f, C2D_Color32(0x32, 0x3B, 0x4C, 0xFF));
    C2D_DrawCircleSolid(cx, cy - 3.0f, 0.21f, r_out - 6.0f, C2D_Color32(0x3C, 0x47, 0x5B, 0x88));

    /* Feedback visual en sectores cardinales */
    if (pressed == BTN_PREV) {
        C2D_DrawCircleSolid(cx - 48.0f, cy, 0.24f, 17.0f, theme->accent_soft);
    } else if (pressed == BTN_NEXT) {
        C2D_DrawCircleSolid(cx + 48.0f, cy, 0.24f, 17.0f, theme->accent_soft);
    } else if (pressed == BTN_SHUFFLE) {
        C2D_DrawCircleSolid(cx, cy - 48.0f, 0.24f, 17.0f, theme->accent_soft);
    } else if (pressed == BTN_REPEAT) {
        C2D_DrawCircleSolid(cx, cy + 48.0f, 0.24f, 17.0f, theme->accent_soft);
    }

    /* Separadores sutiles diagonales */
    C2D_DrawLine(cx - 49.0f, cy - 49.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA),
                 cx - 22.0f, cy - 22.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA), 1.2f, 0.23f);
    C2D_DrawLine(cx + 49.0f, cy - 49.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA),
                 cx + 22.0f, cy - 22.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA), 1.2f, 0.23f);
    C2D_DrawLine(cx - 49.0f, cy + 49.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA),
                 cx - 22.0f, cy + 22.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA), 1.2f, 0.23f);
    C2D_DrawLine(cx + 49.0f, cy + 49.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA),
                 cx + 22.0f, cy + 22.0f, C2D_Color32(0x10, 0x15, 0x1E, 0xAA), 1.2f, 0.23f);

    /* Iconos y etiquetas sobre la rueda */
    ui_draw_icon_prev(cx - 50.0f, cy, 13.5f, 0.28f,
                      pressed == BTN_PREV ? theme->accent_hi : UI_COL_TEXT);
    ui_draw_icon_next(cx + 50.0f, cy, 13.5f, 0.28f,
                      pressed == BTN_NEXT ? theme->accent_hi : UI_COL_TEXT);
    ui_draw_text(app->text_buf, "SHUF", cx, cy - 57.0f, 0.28f, 0.36f,
                 app->player.shuffle ? theme->accent_hi : UI_COL_TEXT_DIM,
                 C2D_AlignCenter);
    const char* rep_lbl = (app->player.repeat == REPEAT_ONE) ? "REP 1"
                          : (app->player.repeat == REPEAT_ALL) ? "REP *"
                                                               : "REP";
    ui_draw_text(app->text_buf, rep_lbl, cx, cy + 44.0f, 0.28f, 0.36f,
                 app->player.repeat != REPEAT_OFF ? theme->accent_hi : UI_COL_TEXT_DIM,
                 C2D_AlignCenter);

    /* Botón central Play/Pausa brillante */
    bool pp_pressed = (pressed == BTN_PLAY_PAUSE);
    C2D_DrawCircleSolid(cx, cy, 0.30f, r_in + 2.0f, UI_COL_BEVEL_SHADOW);
    C2D_DrawCircleSolid(cx, cy, 0.32f, r_in,
                        pp_pressed ? theme->accent_dark
                                   : (app->player.playing ? theme->accent : UI_COL_CHROME_MID));
    /* Brillo superior estilo burbuja Aero */
    C2D_DrawCircleSolid(cx, cy - 7.0f, 0.34f, r_in * 0.66f,
                        pp_pressed ? C2D_Color32(0xFF, 0xFF, 0xFF, 0x10)
                                   : C2D_Color32(0xFF, 0xFF, 0xFF, 0x3A));

    if (app->player.playing) {
        ui_draw_icon_pause(cx, cy, 19.0f, 0.38f, UI_COL_TEXT);
    } else {
        ui_draw_icon_play(cx + 2.0f, cy, 19.0f, 0.38f, UI_COL_TEXT);
    }
}

static void draw_player_panel(const AppState* app, const UiThemePalette* theme) {
    const bool has_tracks = (app->player.has_active_track ||
                             (app->player.track_count > 0 && app->player.tracks != NULL));
    const bool is_starred = app->player.has_active_track
                                ? app->player.active_track.starred
                                : (has_tracks ? app->player.tracks[app->player.current_track].starred : false);
    const PlayerButtonId pressed = app->ui.pressed_btn;

    draw_control_wheel(app, theme);

    /* Columna derecha de 5 botones táctiles */
    const float bx = UI_SIDE_BTN_X;
    const float bw = UI_SIDE_BTN_W;
    const float bh = UI_SIDE_BTN_H;
    const float gap = UI_SIDE_BTN_GAP;

    /* 0: Shuffle */
    float y = UI_SIDE_BTN_Y0;
    ui_draw_bevel_button(bx, y, bw, bh, 0.25f,
                         app->player.shuffle, pressed == BTN_SHUFFLE,
                         theme->accent, theme->accent_dark);
    ui_draw_text(app->text_buf, app->player.shuffle ? "Shuffle: ON" : "Shuffle: OFF",
                 bx + bw * 0.5f, y + 7.5f, 0.32f, 0.41f,
                 UI_COL_TEXT, C2D_AlignCenter);

    /* 1: Repeat */
    y += bh + gap;
    const char* rep_txt = (app->player.repeat == REPEAT_ONE) ? "Repeat: 1"
                          : (app->player.repeat == REPEAT_ALL) ? "Repeat: ALL"
                                                               : "Repeat: OFF";
    ui_draw_bevel_button(bx, y, bw, bh, 0.25f,
                         app->player.repeat != REPEAT_OFF,
                         pressed == BTN_REPEAT,
                         theme->accent, theme->accent_dark);
    ui_draw_text(app->text_buf, rep_txt,
                 bx + bw * 0.5f, y + 7.5f, 0.32f, 0.41f,
                 UI_COL_TEXT, C2D_AlignCenter);

    /* 2: Favorito (estrella vectorial) */
    y += bh + gap;
    ui_draw_bevel_button(bx, y, bw, bh, 0.25f,
                         is_starred, pressed == BTN_STAR,
                         C2D_Color32(0xC2, 0x8A, 0x16, 0xFF), UI_COL_WARN_DARK);
    ui_draw_icon_star(bx + 20.0f, y + bh * 0.5f, 6.8f, 0.32f,
                      is_starred ? UI_COL_WARN : UI_COL_TEXT_DIM,
                      is_starred);
    ui_draw_text(app->text_buf, is_starred ? "Favorita" : "Favorito",
                 bx + 70.0f, y + 7.5f, 0.32f, 0.41f,
                 UI_COL_TEXT, C2D_AlignCenter);

    /* 3: HOLD / Modo Bolsillo */
    y += bh + gap;
    ui_draw_bevel_button(bx, y, bw, bh, 0.25f,
                         app->pocket_mode, pressed == BTN_HOLD,
                         C2D_Color32(0xC7, 0x82, 0x12, 0xFF), UI_COL_WARN_DARK);
    ui_draw_icon_lock(bx + 20.0f, y + bh * 0.5f, 9.5f, 0.32f,
                      app->pocket_mode ? UI_COL_TEXT_DARK : UI_COL_WARN);
    ui_draw_text(app->text_buf, app->pocket_mode ? "HOLD: ON" : "HOLD",
                 bx + 70.0f, y + 7.5f, 0.32f, 0.41f,
                 app->pocket_mode ? UI_COL_TEXT_DARK : UI_COL_TEXT, C2D_AlignCenter);

    /* 4: Alternar Lista / Reproductor */
    y += bh + gap;
    bool in_list = (app->ui.music_subview == MUSIC_VIEW_LIST);
    ui_draw_bevel_button(bx, y, bw, bh, 0.25f,
                         in_list, pressed == BTN_TOGGLE_VIEW,
                         theme->accent, theme->accent_dark);
    ui_draw_text(app->text_buf, in_list ? "Reproductor" : "Ver Lista",
                 bx + bw * 0.5f, y + 7.5f, 0.32f, 0.41f,
                 UI_COL_TEXT, C2D_AlignCenter);
}

static void draw_settings_panel(const AppState* app, const UiThemePalette* theme) {
    /* Cabecera "Color de interfaz" + nombre del tema actual */
    ui_draw_text(app->text_buf, "Color de interfaz",
                 10.0f, 30.0f, 0.30f, 0.38f, UI_COL_TEXT, C2D_AlignLeft);
    ui_draw_text(app->text_buf, theme->name,
                 310.0f, 30.0f, 0.30f, 0.38f, theme->accent_hi, C2D_AlignRight);

    /* Marco sutil cuando el selector de color tiene foco físico */
    if (app->settings.cursor_row == 0) {
        const float fx = 7.0f;
        const float fy = UI_THEME_SWATCH_Y - 2.0f;
        const float fw = 306.0f;
        const float fh = UI_THEME_SWATCH_H + 4.0f;
        C2D_DrawRectSolid(fx, fy, 0.20f, fw, 1.0f, theme->accent_hi);
        C2D_DrawRectSolid(fx, fy + fh - 1.0f, 0.20f, fw, 1.0f, theme->accent_hi);
        C2D_DrawRectSolid(fx, fy, 0.20f, 1.0f, fh, theme->accent_hi);
        C2D_DrawRectSolid(fx + fw - 1.0f, fy, 0.20f, 1.0f, fh, theme->accent_hi);
    }

    /* 8 muestras visuales (swatches) tocables */
    for (int i = 0; i < (int)THEME_COUNT; i++) {
        const UiThemePalette* sw = ui_theme_get((ThemeId)i);
        float sx = UI_THEME_SWATCH_X0 +
                   (float)i * (UI_THEME_SWATCH_W + UI_THEME_SWATCH_GAP);
        float sy = UI_THEME_SWATCH_Y;
        bool selected = (app->settings.theme_id == (ThemeId)i);

        ui_draw_glossy_bar(sx, sy, UI_THEME_SWATCH_W, UI_THEME_SWATCH_H,
                           0.24f, sw->accent_hi, sw->accent_dark);

        if (selected) {
            C2D_DrawRectSolid(sx - 1.0f, sy - 1.0f, 0.28f,
                              UI_THEME_SWATCH_W + 2.0f, 2.0f, UI_COL_TEXT);
            C2D_DrawRectSolid(sx - 1.0f, sy + UI_THEME_SWATCH_H - 1.0f, 0.28f,
                              UI_THEME_SWATCH_W + 2.0f, 2.0f, UI_COL_TEXT);
            C2D_DrawRectSolid(sx - 1.0f, sy - 1.0f, 0.28f,
                              2.0f, UI_THEME_SWATCH_H + 2.0f, UI_COL_TEXT);
            C2D_DrawRectSolid(sx + UI_THEME_SWATCH_W - 1.0f, sy - 1.0f, 0.28f,
                              2.0f, UI_THEME_SWATCH_H + 2.0f, UI_COL_TEXT);
            C2D_DrawCircleSolid(sx + UI_THEME_SWATCH_W * 0.5f,
                                sy + UI_THEME_SWATCH_H * 0.5f,
                                0.30f, 3.2f, UI_COL_TEXT);
        }
    }

    /* Encabezados de la matriz 4x2 de remapeo de gatillos */
    ui_draw_text(app->text_buf, "Gatillo",
                 UI_SET_TRIG_X + UI_SET_TRIG_W * 0.5f,
                 72.0f, 0.30f, 0.36f, UI_COL_TEXT_DIM, C2D_AlignCenter);
    ui_draw_text(app->text_buf, "Corta",
                 UI_SET_X_SHORT + UI_SET_COL_W * 0.5f,
                 72.0f, 0.30f, 0.36f, theme->accent_hi, C2D_AlignCenter);
    ui_draw_text(app->text_buf, "Larga",
                 UI_SET_X_LONG + UI_SET_COL_W * 0.5f,
                 72.0f, 0.30f, 0.36f, theme->accent_hi, C2D_AlignCenter);

    for (int trig = 0; trig < TRIG_COUNT; trig++) {
        float ry = UI_SET_Y0 + (float)trig * (UI_SET_ROW_H + UI_SET_ROW_GAP);

        /* Etiqueta de gatillo */
        ui_draw_bevel_panel(UI_SET_TRIG_X, ry, UI_SET_TRIG_W, UI_SET_ROW_H, 0.22f,
                            C2D_Color32(0x2E, 0x38, 0x4B, 0xFF),
                            C2D_Color32(0x1B, 0x22, 0x30, 0xFF));
        ui_draw_text(app->text_buf, controls_trigger_name((TriggerId)trig),
                     UI_SET_TRIG_X + UI_SET_TRIG_W * 0.5f, ry + 5.5f, 0.30f,
                     0.46f, UI_COL_TEXT, C2D_AlignCenter);

        /* Acción pulsación corta */
        bool sel_short = (app->settings.cursor_row == 1 + trig * 2);
        ui_draw_bevel_button(UI_SET_X_SHORT, ry, UI_SET_COL_W, UI_SET_ROW_H,
                             0.24f, sel_short, false,
                             theme->select_top, theme->select_bot);
        ui_draw_text(app->text_buf,
                     controls_action_name(app->controls_cfg.bindings[trig].short_press),
                     UI_SET_X_SHORT + UI_SET_COL_W * 0.5f, ry + 6.5f, 0.32f, 0.39f,
                     UI_COL_TEXT, C2D_AlignCenter);

        /* Acción pulsación larga */
        bool sel_long = (app->settings.cursor_row == 1 + trig * 2 + 1);
        ui_draw_bevel_button(UI_SET_X_LONG, ry, UI_SET_COL_W, UI_SET_ROW_H,
                             0.24f, sel_long, false,
                             theme->select_top, theme->select_bot);
        ui_draw_text(app->text_buf,
                     controls_action_name(app->controls_cfg.bindings[trig].long_press),
                     UI_SET_X_LONG + UI_SET_COL_W * 0.5f, ry + 6.5f, 0.32f, 0.39f,
                     UI_COL_TEXT, C2D_AlignCenter);
    }
}

static void draw_preview_panel(const AppState* app, const UiThemePalette* theme) {
    const AppSection sec = app->ui.section;

    if (sec == SEC_PHOTOS) {
        ui_draw_text(app->text_buf, "Galería táctil (Mock - Fase 2)",
                     16.0f, 34.0f, 0.30f, 0.40f, UI_COL_TEXT, C2D_AlignLeft);
        const u32 pal[4] = {
            C2D_Color32(0x1D, 0x6F, 0xB8, 0xFF),
            C2D_Color32(0x28, 0x8F, 0x7A, 0xFF),
            C2D_Color32(0x7A, 0x4E, 0xA8, 0xFF),
            C2D_Color32(0xB8, 0x65, 0x24, 0xFF)
        };
        for (int i = 0; i < 4; i++) {
            float cx = 18.0f + (float)(i % 2) * 148.0f;
            float cy = 56.0f + (float)(i / 2) * 72.0f;
            bool sel = ((app->ui.list_cursor[SEC_PHOTOS] % 4) == i);
            ui_draw_bevel_panel(cx, cy, 136.0f, 64.0f, 0.24f,
                                sel ? theme->accent : UI_COL_PANEL_TOP,
                                sel ? theme->accent_dark : UI_COL_PANEL_BOT);
            C2D_DrawRectangle(cx + 4.0f, cy + 4.0f, 0.26f, 128.0f, 40.0f,
                              pal[i], theme->accent_hi, pal[i], UI_COL_PANEL_INSET);
            if (i < app->photo_count) {
                ui_draw_text(app->text_buf, app->photo_items[i].title,
                             cx + 68.0f, cy + 47.0f, 0.30f, 0.34f,
                             UI_COL_TEXT, C2D_AlignCenter);
            }
        }
    } else if (sec == SEC_VIDEO) {
        ui_draw_bevel_panel(16.0f, 38.0f, 288.0f, 114.0f, 0.22f,
                            UI_COL_PANEL_TOP, UI_COL_PANEL_BOT);
        ui_draw_inset_panel(26.0f, 48.0f, 268.0f, 74.0f, 0.24f);
        ui_draw_icon_play(160.0f, 85.0f, 24.0f, 0.28f, theme->accent_hi);
        ui_draw_text(app->text_buf, "Decodificador H.264 por hardware (MVD)",
                     160.0f, 130.0f, 0.30f, 0.38f, UI_COL_TEXT_DIM, C2D_AlignCenter);

        ui_draw_bevel_button(18.0f, 162.0f, 284.0f, 34.0f, 0.26f,
                             true, false, theme->accent, theme->accent_dark);
        ui_draw_text(app->text_buf, "Tocar para vista previa (Fase 2)",
                     160.0f, 172.0f, 0.32f, 0.41f, UI_COL_TEXT, C2D_AlignCenter);
    } else if (sec == SEC_CAMERA) {
        ui_draw_inset_panel(22.0f, 38.0f, 276.0f, 108.0f, 0.22f);
        /* Mira geométrica del visor CAMU */
        const float vx = 160.0f;
        const float vy = 92.0f;
        C2D_DrawCircleSolid(vx, vy, 0.25f, 26.0f, theme->accent_soft);
        C2D_DrawLine(vx - 14.0f, vy, theme->accent_hi, vx + 14.0f, vy, theme->accent_hi, 1.4f, 0.28f);
        C2D_DrawLine(vx, vy - 14.0f, theme->accent_hi, vx, vy + 14.0f, theme->accent_hi, 1.4f, 0.28f);
        ui_draw_text(app->text_buf, "Visor CAMU (Mock - Fase 2)",
                     vx, 128.0f, 0.30f, 0.38f, UI_COL_TEXT_DIM, C2D_AlignCenter);

        /* Botón disparador */
        C2D_DrawCircleSolid(160.0f, 176.0f, 0.26f, 24.0f, UI_COL_CHROME_HI);
        C2D_DrawCircleSolid(160.0f, 176.0f, 0.28f, 20.0f, theme->accent);
        ui_draw_text(app->text_buf, "CAPTURA", 160.0f, 170.0f, 0.32f, 0.31f,
                     UI_COL_TEXT, C2D_AlignCenter);
    }
}

static void draw_footer(const AppState* app, const UiThemePalette* theme) {
    ui_draw_inset_panel(0.0f, UI_FOOTER_Y, BOTTOM_SCREEN_WIDTH, UI_FOOTER_H, 0.55f);

    if (app->ui.toast_timer > 0.0f && app->ui.toast_text[0] != '\0') {
        u32 top_c = app->ui.toast_is_hold
                        ? C2D_Color32(0xB8, 0x7A, 0x10, 0xFF)
                        : theme->accent;
        u32 bot_c = app->ui.toast_is_hold
                        ? C2D_Color32(0x6E, 0x45, 0x06, 0xFF)
                        : theme->accent_dark;
        ui_draw_glossy_bar(4.0f, UI_FOOTER_Y + 3.0f,
                           BOTTOM_SCREEN_WIDTH - 8.0f, UI_FOOTER_H - 6.0f,
                           0.62f, top_c, bot_c);
        ui_draw_text(app->text_buf, app->ui.toast_text,
                     BOTTOM_SCREEN_WIDTH * 0.5f, UI_FOOTER_Y + 10.0f,
                     0.66f, 0.42f, UI_COL_TEXT, C2D_AlignCenter);
        return;
    }

    char line[64];
    snprintf(line, sizeof(line), "L: %s / %s",
             controls_action_short_name(app->controls_cfg.bindings[TRIG_L].short_press),
             controls_action_short_name(app->controls_cfg.bindings[TRIG_L].long_press));
    ui_draw_text(app->text_buf, line, 10.0f, UI_FOOTER_Y + 3.0f, 0.60f,
                 0.38f, UI_COL_TEXT_DIM, C2D_AlignLeft);

    snprintf(line, sizeof(line), "R: %s / %s",
             controls_action_short_name(app->controls_cfg.bindings[TRIG_R].short_press),
             controls_action_short_name(app->controls_cfg.bindings[TRIG_R].long_press));
    ui_draw_text(app->text_buf, line, 166.0f, UI_FOOTER_Y + 3.0f, 0.60f,
                 0.38f, UI_COL_TEXT_DIM, C2D_AlignLeft);

    snprintf(line, sizeof(line), "ZL: %s / %s",
             controls_action_short_name(app->controls_cfg.bindings[TRIG_ZL].short_press),
             controls_action_short_name(app->controls_cfg.bindings[TRIG_ZL].long_press));
    ui_draw_text(app->text_buf, line, 10.0f, UI_FOOTER_Y + 18.0f, 0.60f,
                 0.38f, theme->accent_hi, C2D_AlignLeft);

    snprintf(line, sizeof(line), "ZR: %s / %s",
             controls_action_short_name(app->controls_cfg.bindings[TRIG_ZR].short_press),
             controls_action_short_name(app->controls_cfg.bindings[TRIG_ZR].long_press));
    ui_draw_text(app->text_buf, line, 166.0f, UI_FOOTER_Y + 18.0f, 0.60f,
                 0.38f, theme->accent_hi, C2D_AlignLeft);
}

void ui_bottom_render(const AppState* app) {
    const UiThemePalette* theme = ui_theme_get(app->settings.theme_id);

    C2D_TargetClear(app->bottom, UI_COL_BG_BOT_END);
    C2D_SceneBegin(app->bottom);

    /* Fondo grafito */
    C2D_DrawRectangle(0.0f, 0.0f, 0.0f, BOTTOM_SCREEN_WIDTH, BOTTOM_SCREEN_HEIGHT,
                      UI_COL_BG_BOT, UI_COL_BG_BOT,
                      UI_COL_BG_BOT_END, UI_COL_BG_BOT_END);

    if (app->ui.section == SEC_MUSIC || app->ui.section == SEC_NAVIDROME) {
        draw_player_panel(app, theme);
    } else if (app->ui.section == SEC_SETTINGS) {
        draw_settings_panel(app, theme);
    } else {
        draw_preview_panel(app, theme);
    }

    /* Overlay sutil cuando el Modo Bolsillo (HOLD) está activo */
    if (app->pocket_mode) {
        C2D_DrawRectSolid(0.0f, UI_TABBAR_H, 0.45f,
                          BOTTOM_SCREEN_WIDTH, UI_FOOTER_Y - UI_TABBAR_H,
                          C2D_Color32(0x0A, 0x0D, 0x14, 0x99));
        ui_draw_bevel_panel(54.0f, 92.0f, 212.0f, 48.0f, 0.48f,
                            C2D_Color32(0x52, 0x3A, 0x0B, 0xEE),
                            C2D_Color32(0x2E, 0x20, 0x05, 0xEE));
        ui_draw_icon_lock(76.0f, 116.0f, 14.0f, 0.52f, UI_COL_WARN);
        ui_draw_text(app->text_buf, "HOLD ACTIVO",
                     170.0f, 100.0f, 0.52f, 0.48f, UI_COL_WARN, C2D_AlignCenter);
        ui_draw_text(app->text_buf, "Gatillos L/R/ZL/ZR operativos",
                     170.0f, 120.0f, 0.52f, 0.36f, UI_COL_TEXT, C2D_AlignCenter);
    }

    draw_tab_bar(app, theme);
    draw_footer(app, theme);
}
