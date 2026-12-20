#include "app_state.h"
#include "controls.h"
#include "ui_theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void format_time_mmss(float seconds, char* out, size_t out_size) {
    if (seconds < 0.0f) {
        seconds = 0.0f;
    }
    int total = (int)seconds;
    int mins = total / 60;
    int secs = total % 60;
    snprintf(out, out_size, "%d:%02d", mins, secs);
}

/* Trunca texto a max_w en una sola medición (sin inflar C2D_TextBuf) respetando UTF-8 */
static void truncate_for_list(C2D_TextBuf buf, const char* src, float scale,
                              float max_w, char* out, size_t out_size) {
    if (out_size == 0) {
        return;
    }
    if (src == NULL) {
        out[0] = '\0';
        return;
    }

    float w = ui_measure_text_width(buf, src, scale);
    if (w <= max_w || w <= 1.0f) {
        snprintf(out, out_size, "%s", src);
        return;
    }

    size_t len = strlen(src);
    size_t est = (size_t)((float)len * (max_w / w));
    if (est > 3) {
        est -= 3;
    } else {
        est = 0;
    }
    if (est > out_size - 4) {
        est = out_size - 4;
    }
    while (est > 0 && ((unsigned char)src[est] & 0xC0u) == 0x80u) {
        est--;
    }

    memcpy(out, src, est);
    memcpy(out + est, "...", 4);
}

static u32 blend_rgb(u32 a, u32 b, float t, u8 alpha) {
    float r_a = (float)(a & 0xFFu);
    float g_a = (float)((a >> 8) & 0xFFu);
    float b_a = (float)((a >> 16) & 0xFFu);
    float r_b = (float)(b & 0xFFu);
    float g_b = (float)((b >> 8) & 0xFFu);
    float b_b = (float)((b >> 16) & 0xFFu);
    u8 r = (u8)(r_a + (r_b - r_a) * t);
    u8 g = (u8)(g_a + (g_b - g_a) * t);
    u8 bl = (u8)(b_a + (b_b - b_a) * t);
    return C2D_Color32(r, g, bl, alpha);
}

static void draw_status_bar(const AppState* app, const UiThemePalette* theme) {
    const float h = UI_STATUSBAR_H;
    ui_draw_glossy_bar(0.0f, 0.0f, TOP_SCREEN_WIDTH, h, 0.80f,
                       C2D_Color32(0x2B, 0x35, 0x48, 0xFF),
                       C2D_Color32(0x14, 0x19, 0x24, 0xFF));
    C2D_DrawRectSolid(0.0f, h - 1.0f, 0.82f, TOP_SCREEN_WIDTH, 1.0f, theme->accent_dark);

    /* Nombre de la aplicación */
    ui_draw_text(app->text_buf, APP_NAME, 8.0f, 3.5f, 0.86f, 0.46f,
                 UI_COL_TEXT, C2D_AlignLeft);

    /* Etiqueta de origen (SD o NAVIDROME) con color dinámico del tema */
    MediaSource src = SRC_SD;
    if (app->ui.section == SEC_NAVIDROME) {
        src = SRC_NAVIDROME;
    } else if (app->player.has_active_track) {
        src = app->player.current_source;
    } else if (app->player.track_count > 0) {
        src = app->player.tracks[app->player.current_track].source;
    }

    const bool is_navi = (src == SRC_NAVIDROME);
    const char* src_label = is_navi ? "NAVIDROME" : "SD";
    const float pill_x = 80.0f;
    const float pill_w = is_navi ? 68.0f : 30.0f;
    C2D_DrawRectSolid(pill_x, 4.0f, 0.84f, pill_w, 14.0f, theme->badge_bg);
    C2D_DrawRectSolid(pill_x, 4.0f, 0.85f, pill_w, 1.0f,
                      is_navi ? theme->accent_hi : theme->accent);
    C2D_DrawRectSolid(pill_x, 17.0f, 0.85f, pill_w, 1.0f, theme->accent_dark);
    ui_draw_text(app->text_buf, src_label, pill_x + pill_w * 0.5f, 5.0f, 0.87f,
                 0.36f, theme->badge_fg, C2D_AlignCenter);

    /* Derecha -> izquierda: Reloj real, batería, Wi-Fi, MUTE, HOLD */
    char clock_buf[16];
    snprintf(clock_buf, sizeof(clock_buf), "%02d:%02d",
             app->status.hour, app->status.minute);
    float rx = TOP_SCREEN_WIDTH - 8.0f;
    ui_draw_text(app->text_buf, clock_buf, rx, 3.5f, 0.86f, 0.46f,
                 UI_COL_TEXT, C2D_AlignRight);

    rx -= 42.0f;
    ui_draw_icon_battery(rx - 22.0f, 6.0f, 0.86f,
                         app->status.battery_level, app->status.battery_charging);
    rx -= 30.0f;

    ui_draw_icon_wifi(rx - 14.0f, 6.0f, 0.86f,
                      app->status.wifi_strength, app->status.wifi_connected,
                      theme->accent_hi);
    rx -= 22.0f;

    if (app->player.muted) {
        const float mw = 36.0f;
        rx -= mw;
        C2D_DrawRectSolid(rx, 4.0f, 0.85f, mw, 14.0f,
                          C2D_Color32(0x6E, 0x1A, 0x26, 0xFF));
        C2D_DrawRectSolid(rx, 4.0f, 0.86f, mw, 1.0f, UI_COL_ERR);
        ui_draw_text(app->text_buf, "MUTE", rx + mw * 0.5f, 5.0f, 0.87f,
                     0.34f, UI_COL_ERR, C2D_AlignCenter);
        rx -= 6.0f;
    }

    if (app->pocket_mode) {
        const float hw = 50.0f;
        rx -= hw;
        bool flash = app->ui.hold_notice_flash > 0.0f;
        u32 bg = flash ? UI_COL_WARN : C2D_Color32(0x66, 0x48, 0x0A, 0xFF);
        u32 fg = flash ? UI_COL_TEXT_DARK : UI_COL_WARN;
        C2D_DrawRectSolid(rx, 4.0f, 0.85f, hw, 14.0f, bg);
        C2D_DrawRectSolid(rx, 4.0f, 0.86f, hw, 1.0f, UI_COL_WARN);
        ui_draw_icon_lock(rx + 9.0f, 11.0f, 8.0f, 0.88f, fg);
        ui_draw_text(app->text_buf, "HOLD", rx + 31.0f, 5.0f, 0.88f,
                     0.35f, fg, C2D_AlignCenter);
    }
}

static void draw_cover_art(const AppState* app, const TrackInfo* track,
                           const UiThemePalette* theme,
                           float anim_time, bool playing) {
    const float fx = 14.0f;
    const float fy = 30.0f;
    const float fw = 116.0f;
    const float fh = 116.0f;

    /* Marco biselado con reborde interior del tema activo */
    ui_draw_bevel_panel(fx, fy, fw, fh, 0.55f,
                        C2D_Color32(0x3D, 0x48, 0x5C, 0xFF),
                        C2D_Color32(0x16, 0x1B, 0x26, 0xFF));
    C2D_DrawRectSolid(fx + 1.0f, fy + 1.0f, 0.56f, fw - 2.0f, 1.0f, theme->accent);
    C2D_DrawRectSolid(fx + 1.0f, fy + fh - 2.0f, 0.56f, fw - 2.0f, 1.0f, theme->accent_dark);
    C2D_DrawRectSolid(fx + 1.0f, fy + 1.0f, 0.56f, 1.0f, fh - 2.0f, theme->accent);
    C2D_DrawRectSolid(fx + fw - 2.0f, fy + 1.0f, 0.56f, 1.0f, fh - 2.0f, theme->accent_dark);

    const float x = fx + 2.0f;
    const float y = fy + 2.0f;
    const float s = 112.0f;

    /* Si hay textura real de Navidrome cargada en GPU para esta pista, dibujarla */
    if (app->player.cover_tex_loaded &&
        track->source == SRC_NAVIDROME &&
        track->cover_art_id[0] != '\0' &&
        strcmp(app->player.cover_tex_id, track->cover_art_id) == 0) {
        static const Tex3DS_SubTexture sub = {
            .width  = 128,
            .height = 128,
            .left   = 0.0f,
            .top    = 1.0f,
            .right  = 1.0f,
            .bottom = 0.0f
        };
        C2D_Image img = {
            .tex    = (C3D_Tex*)&app->player.cover_tex,
            .subtex = &sub
        };
        const float scale = s / 128.0f;
        C2D_DrawImageAt(img, x, y, 0.60f, NULL, scale, scale);
    } else {
        const float cx = x + s * 0.5f;
        const float cy = y + s * 0.5f;

        /* Fondo degradado de carátula */
        C2D_DrawRectangle(x, y, 0.58f, s, s,
                          track->cover_color_a, track->cover_accent,
                          track->cover_color_b, track->cover_color_a);

        /* Anillos estilo disco/vinilo + halo aero */
        C2D_DrawCircleSolid(cx, cy, 0.59f, 44.0f, C2D_Color32(0x0A, 0x0E, 0x18, 0xB8));
        C2D_DrawCircleSolid(cx, cy, 0.60f, 38.0f, C2D_Color32(0x1C, 0x24, 0x36, 0xC8));
        C2D_DrawCircleSolid(cx, cy, 0.61f, 31.0f, C2D_Color32(0x0D, 0x12, 0x1E, 0xCC));
        C2D_DrawCircleSolid(cx, cy, 0.62f, 22.0f, track->cover_accent);
        C2D_DrawCircleSolid(cx, cy, 0.63f, 8.0f, C2D_Color32(0xF0, 0xF6, 0xFF, 0xE0));
        C2D_DrawCircleSolid(cx, cy, 0.64f, 3.5f, C2D_Color32(0x14, 0x1A, 0x26, 0xFF));

        /* Reflejo diagonal animado cuando está reproduciendo */
        float angle = playing ? (anim_time * 1.1f) : 0.65f;
        float sx = cx + cosf(angle) * 28.0f;
        float sy = cy + sinf(angle) * 28.0f;
        C2D_DrawTriangle(cx, cy, C2D_Color32(0xFF, 0xFF, 0xFF, 0x32),
                         sx - 10.0f, sy + 12.0f, C2D_Color32(0xFF, 0xFF, 0xFF, 0x00),
                         sx + 10.0f, sy - 12.0f, C2D_Color32(0xFF, 0xFF, 0xFF, 0x00),
                         0.65f);
    }

    /* Brillo superior estilo Frutiger Aero */
    C2D_DrawRectangle(x, y, 0.66f, s, s * 0.34f,
                      C2D_Color32(0xFF, 0xFF, 0xFF, 0x28),
                      C2D_Color32(0xFF, 0xFF, 0xFF, 0x14),
                      C2D_Color32(0xFF, 0xFF, 0xFF, 0x02),
                      C2D_Color32(0xFF, 0xFF, 0xFF, 0x00));

    /* Reflejo inferior sutil teñido con el color del tema */
    u32 r_top = blend_rgb(track->cover_color_b, theme->accent, 0.40f, 0x5A);
    u32 r_bot = blend_rgb(track->cover_color_b, theme->accent_dark, 0.50f, 0x00);
    C2D_DrawRectangle(x, fy + fh + 2.0f, 0.20f, s, 14.0f,
                      r_top, r_top, r_bot, r_bot);
}

static void draw_status_chip(C2D_TextBuf buf, float x, float y, float w,
                             const char* label, bool active,
                             u32 active_bg, u32 active_col) {
    u32 bg = active ? active_bg : C2D_Color32(0x19, 0x20, 0x2D, 0xFF);
    u32 fg = active ? active_col : C2D_Color32(0x64, 0x74, 0x8A, 0xFF);
    C2D_DrawRectSolid(x, y, 0.30f, w, 17.0f, bg);
    C2D_DrawRectSolid(x, y, 0.31f, w, 1.0f, active ? active_col : UI_COL_BEVEL_SHADOW);
    C2D_DrawRectSolid(x, y + 16.0f, 0.31f, w, 1.0f, UI_COL_BEVEL_SHADOW);
    ui_draw_text(buf, label, x + w * 0.5f, y + 2.5f, 0.32f, 0.36f, fg, C2D_AlignCenter);
}

static void draw_empty_library_state(const AppState* app, const UiThemePalette* theme) {
    ui_draw_bevel_panel(16.0f, 34.0f, 368.0f, 186.0f, 0.25f,
                        UI_COL_PANEL_TOP, UI_COL_PANEL_BOT);
    C2D_DrawRectSolid(16.0f, 34.0f, 0.27f, 368.0f, 2.0f, theme->accent);

    ui_draw_text(app->text_buf, "Sin archivos de audio en la SD",
                 TOP_SCREEN_WIDTH * 0.5f, 64.0f, 0.34f, 0.56f,
                 UI_COL_TEXT, C2D_AlignCenter);

    ui_draw_inset_panel(30.0f, 96.0f, 340.0f, 60.0f, 0.28f);
    ui_draw_text(app->text_buf, "Coloca archivos FLAC, MP3, WAV u OGG en:",
                 TOP_SCREEN_WIDTH * 0.5f, 108.0f, 0.34f, 0.40f,
                 UI_COL_TEXT_DIM, C2D_AlignCenter);

    char path_fit[96];
    truncate_for_list(app->text_buf, app->config.music_dir, 0.42f, 318.0f,
                      path_fit, sizeof(path_fit));
    ui_draw_text(app->text_buf, path_fit,
                 TOP_SCREEN_WIDTH * 0.5f, 128.0f, 0.34f, 0.42f,
                 theme->accent_hi, C2D_AlignCenter);

    if (!audio_engine_is_available(&app->audio)) {
        ui_draw_text(app->text_buf, audio_engine_error(&app->audio),
                     TOP_SCREEN_WIDTH * 0.5f, 168.0f, 0.34f, 0.36f,
                     UI_COL_ERR, C2D_AlignCenter);
    } else {
        ui_draw_text(app->text_buf, "[SELECT] Re-escanear tarjeta SD",
                     TOP_SCREEN_WIDTH * 0.5f, 170.0f, 0.34f, 0.40f,
                     UI_COL_OK, C2D_AlignCenter);
    }

    ui_draw_text(app->text_buf, "También busca en sdmc:/3ds/3MediaDS/music",
                 TOP_SCREEN_WIDTH * 0.5f, 194.0f, 0.34f, 0.34f,
                 UI_COL_TEXT_DIM, C2D_AlignCenter);
}

static void draw_now_playing(const AppState* app, const UiThemePalette* theme) {
    if (!app->player.has_active_track && (app->player.track_count <= 0 || app->player.tracks == NULL)) {
        draw_empty_library_state(app, theme);
        return;
    }

    const TrackInfo* track = app->player.has_active_track
                                 ? &app->player.active_track
                                 : &app->player.tracks[app->player.current_track];

    draw_cover_art(app, track, theme, app->ui.anim_time, app->player.playing);

    /* Marquee del título (clipping limpio con tiras de fondo en z=0.50) */
    const float tx = 140.0f;
    const float ty = 32.0f;
    const float max_title_w = 244.0f;
    const float title_scale = 0.62f;
    const float title_w = ui_measure_text_width(app->text_buf, track->title, title_scale);

    if (title_w > max_title_w) {
        const float wrap_w = title_w + 40.0f;
        float offset = fmodf(app->player.marquee_offset_px, wrap_w);
        if (offset < 0.0f) {
            offset += wrap_w;
        }
        ui_draw_text(app->text_buf, track->title, tx - offset, ty, 0.25f,
                     title_scale, UI_COL_TEXT, C2D_AlignLeft);
        ui_draw_text(app->text_buf, track->title, tx - offset + wrap_w, ty, 0.25f,
                     title_scale, UI_COL_TEXT, C2D_AlignLeft);
    } else {
        ui_draw_text(app->text_buf, track->title, tx, ty, 0.25f,
                     title_scale, UI_COL_TEXT, C2D_AlignLeft);
    }

    /* Tiras de máscara coincidentes con el degradado de fondo (y=26..60) */
    C2D_DrawRectangle(128.0f, 26.0f, 0.50f, 11.0f, 34.0f,
                      C2D_Color32(0x13, 0x17, 0x1E, 0xFF),
                      C2D_Color32(0x13, 0x17, 0x1E, 0xFF),
                      C2D_Color32(0x12, 0x16, 0x1D, 0xFF),
                      C2D_Color32(0x12, 0x16, 0x1D, 0xFF));
    C2D_DrawRectangle(386.0f, 26.0f, 0.50f, 14.0f, 34.0f,
                      C2D_Color32(0x13, 0x17, 0x1E, 0xFF),
                      C2D_Color32(0x13, 0x17, 0x1E, 0xFF),
                      C2D_Color32(0x12, 0x16, 0x1D, 0xFF),
                      C2D_Color32(0x12, 0x16, 0x1D, 0xFF));

    /* Artista y álbum */
    ui_draw_text(app->text_buf, track->artist, tx, 60.0f, 0.30f,
                 0.50f, theme->accent_hi, C2D_AlignLeft);
    ui_draw_text(app->text_buf, track->album, tx, 80.0f, 0.30f,
                 0.44f, UI_COL_TEXT_DIM, C2D_AlignLeft);

    /* Badge de calidad teñido con el tema */
    ui_draw_inset_panel(tx, 101.0f, 198.0f, 20.0f, 0.28f);
    C2D_DrawRectSolid(tx + 1.0f, 101.0f, 0.30f, 196.0f, 1.0f, theme->accent);
    ui_draw_text(app->text_buf, track->quality_badge, tx + 8.0f, 104.5f, 0.32f,
                 0.40f, theme->accent_hi, C2D_AlignLeft);

    if (!audio_engine_is_available(&app->audio)) {
        ui_draw_text(app->text_buf, "DSP no disp. (falta dspfirm.cdc)",
                     tx, 149.0f, 0.34f, 0.33f, UI_COL_ERR, C2D_AlignLeft);
    } else if (app->player.buffering) {
        ui_draw_text(app->text_buf, "Buffering...",
                     tx, 149.0f, 0.34f, 0.35f, UI_COL_WARN, C2D_AlignLeft);
    }

    /* Chips de estado */
    draw_status_chip(app->text_buf, tx, 128.0f, 50.0f,
                     app->player.playing ? "PLAY" : "PAUSA",
                     app->player.playing,
                     C2D_Color32(0x12, 0x3A, 0x26, 0xFF), UI_COL_OK);
    draw_status_chip(app->text_buf, tx + 56.0f, 128.0f, 44.0f,
                     "SHUF", app->player.shuffle, theme->badge_bg, theme->accent_hi);

    const char* rep_lbl = (app->player.repeat == REPEAT_ONE) ? "REP 1"
                          : (app->player.repeat == REPEAT_ALL) ? "REP ALL"
                                                               : "REP";
    draw_status_chip(app->text_buf, tx + 106.0f, 128.0f, 56.0f,
                     rep_lbl, app->player.repeat != REPEAT_OFF,
                     theme->badge_bg, theme->accent_hi);

    /* Estrella de favorita */
    ui_draw_icon_star(tx + 180.0f, 136.5f, 7.8f, 0.34f,
                      track->starred ? UI_COL_WARN : UI_COL_TEXT_DIM,
                      track->starred);

    /* Visualizador de espectro de 20 barras */
    const float eq_x = 16.0f;
    const float eq_y = 165.0f;
    const float eq_w = 368.0f;
    const float eq_h = 38.0f;
    ui_draw_inset_panel(eq_x, eq_y, eq_w, eq_h, 0.25f);

    const float pad_x = 8.0f;
    const float gap = 3.0f;
    const float usable_w = eq_w - pad_x * 2.0f;
    const float bar_w = (usable_w - gap * (float)(EQ_BAR_COUNT - 1)) / (float)EQ_BAR_COUNT;
    const float max_bh = eq_h - 8.0f;
    const float base_y = eq_y + eq_h - 4.0f;

    for (int i = 0; i < EQ_BAR_COUNT; i++) {
        float val = app->player.eq_bars[i];
        float pk = app->player.eq_peaks[i];
        if (val < 0.0f) {
            val = 0.0f;
        } else if (val > 1.0f) {
            val = 1.0f;
        }
        if (pk < val) {
            pk = val;
        } else if (pk > 1.0f) {
            pk = 1.0f;
        }

        float bx = eq_x + pad_x + (float)i * (bar_w + gap);
        float bh = val * max_bh;
        if (bh < 2.0f) {
            bh = 2.0f;
        }
        C2D_DrawRectangle(bx, base_y - bh, 0.30f, bar_w, bh,
                          theme->eq_top, theme->eq_top,
                          theme->eq_bottom, theme->eq_bottom);

        float py = base_y - (pk * max_bh) - 2.0f;
        if (py < eq_y + 2.0f) {
            py = eq_y + 2.0f;
        }
        C2D_DrawRectSolid(bx, py, 0.32f, bar_w, 2.0f,
                          pk > 0.80f ? UI_COL_WARN : theme->accent_hi);
    }

    /* Barra de progreso brillante + tiempos */
    const float pb_x = 16.0f;
    const float pb_y = 209.0f;
    const float pb_w = 368.0f;
    const float pb_h = 9.0f;
    ui_draw_inset_panel(pb_x, pb_y, pb_w, pb_h, 0.26f);

    float progress = 0.0f;
    if (track->duration_sec > 0.01f) {
        progress = app->player.elapsed_sec / track->duration_sec;
        if (progress < 0.0f) {
            progress = 0.0f;
        } else if (progress > 1.0f) {
            progress = 1.0f;
        }
    }

    float fill_w = (pb_w - 2.0f) * progress;
    if (fill_w > 1.0f) {
        ui_draw_glossy_bar(pb_x + 1.0f, pb_y + 1.0f, fill_w, pb_h - 2.0f, 0.30f,
                           theme->accent_hi, theme->accent_dark);
        /* Cabezal luminoso */
        float knob_x = pb_x + 1.0f + fill_w;
        if (knob_x > pb_x + pb_w - 4.0f) {
            knob_x = pb_x + pb_w - 4.0f;
        }
        C2D_DrawCircleSolid(knob_x, pb_y + pb_h * 0.5f, 0.33f, 6.2f, theme->accent_soft);
        C2D_DrawCircleSolid(knob_x, pb_y + pb_h * 0.5f, 0.35f, 3.8f, UI_COL_TEXT);
    }

    char t_elapsed[16];
    char t_total[16];
    format_time_mmss(app->player.elapsed_sec, t_elapsed, sizeof(t_elapsed));
    format_time_mmss(track->duration_sec, t_total, sizeof(t_total));

    ui_draw_text(app->text_buf, t_elapsed, pb_x, 221.0f, 0.32f,
                 0.42f, UI_COL_TEXT, C2D_AlignLeft);
    ui_draw_text(app->text_buf, "[B] Lista   [X/Y] Pestañas",
                 TOP_SCREEN_WIDTH * 0.5f, 222.0f, 0.32f,
                 0.38f, UI_COL_TEXT_DIM, C2D_AlignCenter);
    ui_draw_text(app->text_buf, t_total, pb_x + pb_w, 221.0f, 0.32f,
                 0.42f, UI_COL_TEXT_DIM, C2D_AlignRight);
}

static void draw_list_row(const AppState* app, const UiThemePalette* theme,
                          float y, bool selected, const char* title,
                          const char* subtitle, const char* tag,
                          bool starred, bool is_playing) {
    const float rx = 12.0f;
    const float rw = 368.0f;
    const float rh = 26.0f;

    if (selected) {
        ui_draw_glossy_bar(rx, y, rw, rh, 0.30f, theme->select_top, theme->select_bot);
    } else {
        C2D_DrawRectangle(rx, y, 0.24f, rw, rh,
                          C2D_Color32(0x1B, 0x22, 0x30, 0xCC),
                          C2D_Color32(0x1B, 0x22, 0x30, 0xCC),
                          C2D_Color32(0x14, 0x1A, 0x25, 0xCC),
                          C2D_Color32(0x14, 0x1A, 0x25, 0xCC));
        C2D_DrawRectSolid(rx, y + rh - 1.0f, 0.26f, rw, 1.0f, UI_COL_BEVEL_SHADOW);
    }

    float text_x = rx + 8.0f;
    if (is_playing) {
        ui_draw_icon_play(text_x + 4.0f, y + rh * 0.5f, 7.0f, 0.34f,
                          selected ? UI_COL_TEXT : theme->accent_hi);
        text_x += 13.0f;
    }

    float max_text_w = is_playing ? 256.0f : 270.0f;
    char title_fit[96];
    char sub_fit[96];
    truncate_for_list(app->text_buf, title, 0.44f, max_text_w, title_fit, sizeof(title_fit));
    truncate_for_list(app->text_buf, subtitle, 0.36f, max_text_w, sub_fit, sizeof(sub_fit));

    ui_draw_text(app->text_buf, title_fit, text_x, y + 1.0f, 0.33f,
                 0.44f, UI_COL_TEXT, C2D_AlignLeft);
    ui_draw_text(app->text_buf, sub_fit, text_x, y + 14.0f, 0.33f,
                 0.36f, selected ? C2D_Color32(0xEC, 0xF5, 0xFF, 0xFF) : UI_COL_TEXT_DIM,
                 C2D_AlignLeft);

    float tag_rx = rx + rw - 8.0f;
    if (starred) {
        ui_draw_icon_star(tag_rx - 6.0f, y + rh * 0.5f, 5.2f, 0.34f, UI_COL_WARN, true);
        tag_rx -= 16.0f;
    }
    if (tag != NULL && tag[0] != '\0') {
        ui_draw_text(app->text_buf, tag, tag_rx, y + 7.0f, 0.33f,
                     0.38f, selected ? UI_COL_TEXT : theme->accent_hi,
                     C2D_AlignRight);
    }
}

static void draw_section_list(const AppState* app, const UiThemePalette* theme) {
    const AppSection sec = app->ui.section;
    const char* heading = "Lista";
    switch (sec) {
        case SEC_MUSIC:
            heading = "Biblioteca Local (SD)";
            break;
        case SEC_NAVIDROME:
            heading = (app->navi_subview == NAVI_VIEW_SONGS && app->navi_album_title[0] != '\0')
                          ? app->navi_album_title
                          : "Navidrome · Álbumes";
            break;
        case SEC_PHOTOS:
            heading = "Galería de Fotos (Fase 4)";
            break;
        case SEC_VIDEO:
            heading = "Videos H.264 / MVD (Fase 4)";
            break;
        case SEC_CAMERA:
            heading = "Modos de Cámara CAMU (Fase 4)";
            break;
        default:
            break;
    }

    if (sec == SEC_MUSIC && app->player.track_count <= 0) {
        draw_empty_library_state(app, theme);
        return;
    }

    if (sec == SEC_NAVIDROME) {
        const char* msg = NULL;
        const char* sub = "[SELECT] Reintentar";
        if (!navidrome_is_configured(&app->config)) {
            msg = "Configura navidrome en";
            sub = "sdmc:/3ds/3MediaDS/config.json";
        } else if (!app->status.wifi_connected) {
            msg = "Sin conexión Wi-Fi";
            sub = "Activa el Wi-Fi y pulsa SELECT";
        } else if (app->navi_loading) {
            msg = "Cargando desde Navidrome...";
            sub = "Subsonic API";
        } else if (app->navi_status_msg[0] != '\0' &&
                   app_get_section_item_count(app, sec) == 0) {
            msg = app->navi_status_msg;
        }
        if (msg != NULL) {
            ui_draw_bevel_panel(16.0f, 34.0f, 368.0f, 186.0f, 0.25f,
                                UI_COL_PANEL_TOP, UI_COL_PANEL_BOT);
            C2D_DrawRectSolid(16.0f, 34.0f, 0.27f, 368.0f, 2.0f, theme->accent);
            ui_draw_text(app->text_buf, "Navidrome / Subsonic",
                         TOP_SCREEN_WIDTH * 0.5f, 68.0f, 0.34f, 0.54f,
                         UI_COL_TEXT, C2D_AlignCenter);
            ui_draw_inset_panel(28.0f, 102.0f, 344.0f, 62.0f, 0.28f);
            ui_draw_text(app->text_buf, msg,
                         TOP_SCREEN_WIDTH * 0.5f, 114.0f, 0.34f, 0.42f,
                         theme->accent_hi, C2D_AlignCenter);
            ui_draw_text(app->text_buf, sub,
                         TOP_SCREEN_WIDTH * 0.5f, 136.0f, 0.34f, 0.38f,
                         UI_COL_TEXT_DIM, C2D_AlignCenter);
            return;
        }
    }

    const int count = app_get_section_item_count(app, sec);
    const int cursor = app->ui.list_cursor[sec];
    const int visible = 6;

    /* Cabecera de la lista (z=0.55 para ocultar filas al hacer scroll) */
    C2D_DrawRectangle(0.0f, 22.0f, 0.55f, TOP_SCREEN_WIDTH, 28.0f,
                      C2D_Color32(0x16, 0x1C, 0x28, 0xFF),
                      C2D_Color32(0x16, 0x1C, 0x28, 0xFF),
                      C2D_Color32(0x12, 0x17, 0x22, 0xFF),
                      C2D_Color32(0x12, 0x17, 0x22, 0xFF));
    C2D_DrawRectSolid(12.0f, 48.0f, 0.56f, 376.0f, 1.0f, theme->accent);
    ui_draw_text(app->text_buf, heading, 14.0f, 29.0f, 0.58f,
                 0.48f, UI_COL_TEXT, C2D_AlignLeft);

    char count_buf[24];
    snprintf(count_buf, sizeof(count_buf), "%d / %d", count > 0 ? cursor + 1 : 0, count);
    ui_draw_text(app->text_buf, count_buf, 386.0f, 30.0f, 0.58f,
                 0.42f, theme->accent_hi, C2D_AlignRight);

    /* Área de filas con scroll suave */
    const float list_y0 = 52.0f;
    const float row_step = 28.0f;
    const float scroll_px = app->ui.list_scroll_smooth[sec] * row_step;

    if (sec == SEC_MUSIC) {
        for (int i = 0; i < app->player.track_count; i++) {
            float ry = list_y0 + (float)i * row_step - scroll_px;
            if (ry + row_step < list_y0 - 2.0f || ry > 224.0f) {
                continue;
            }
            const TrackInfo* t = &app->player.tracks[i];
            char dur[16];
            format_time_mmss(t->duration_sec, dur, sizeof(dur));
            draw_list_row(app, theme, ry, i == cursor, t->title, t->artist, dur,
                          t->starred, i == app->player.current_track);
        }
    } else if (sec == SEC_NAVIDROME) {
        if (app->navi_subview == NAVI_VIEW_ALBUMS && app->navi_albums != NULL) {
            for (int i = 0; i < app->navi_album_count; i++) {
                const NavidromeAlbum* a = &app->navi_albums[i];
                float ry = list_y0 + (float)i * row_step - scroll_px;
                if (ry + row_step >= list_y0 - 2.0f && ry <= 224.0f) {
                    char tag[16];
                    snprintf(tag, sizeof(tag), "%d p.", a->song_count);
                    draw_list_row(app, theme, ry, i == cursor, a->title, a->artist,
                                  tag, false, false);
                }
            }
        } else if (app->player.navidrome_tracks != NULL) {
            for (int i = 0; i < app->player.navidrome_count; i++) {
                const TrackInfo* t = &app->player.navidrome_tracks[i];
                float ry = list_y0 + (float)i * row_step - scroll_px;
                if (ry + row_step >= list_y0 - 2.0f && ry <= 224.0f) {
                    char dur[16];
                    format_time_mmss(t->duration_sec, dur, sizeof(dur));
                    bool is_cur = (app->player.has_active_track &&
                                   app->player.current_source == SRC_NAVIDROME &&
                                   strcmp(app->player.active_track.navidrome_id, t->navidrome_id) == 0);
                    draw_list_row(app, theme, ry, i == cursor, t->title, t->artist,
                                  dur, t->starred, is_cur);
                }
            }
        }
    } else {
        const ListEntry* items = NULL;
        if (sec == SEC_PHOTOS) {
            items = app->photo_items;
        } else if (sec == SEC_VIDEO) {
            items = app->video_items;
        } else if (sec == SEC_CAMERA) {
            items = app->camera_items;
        }
        if (items != NULL) {
            for (int i = 0; i < count; i++) {
                float ry = list_y0 + (float)i * row_step - scroll_px;
                if (ry + row_step < list_y0 - 2.0f || ry > 224.0f) {
                    continue;
                }
                draw_list_row(app, theme, ry, i == cursor, items[i].title,
                              items[i].subtitle, items[i].tag, false, false);
            }
        }
    }

    /* Máscara inferior del viewport + pie de ayuda */
    C2D_DrawRectangle(0.0f, 220.0f, 0.55f, TOP_SCREEN_WIDTH, 20.0f,
                      C2D_Color32(0x0C, 0x0F, 0x16, 0xFF),
                      C2D_Color32(0x0C, 0x0F, 0x16, 0xFF),
                      UI_COL_BG_TOP_BOT, UI_COL_BG_TOP_BOT);
    ui_draw_text(app->text_buf,
                 (sec == SEC_MUSIC || sec == SEC_NAVIDROME)
                     ? "[A] Reproducir   [B] Now Playing   [X/Y] Pestañas"
                     : "[A] Vista previa   [B] Reproductor   [X/Y] Pestañas",
                 TOP_SCREEN_WIDTH * 0.5f, 223.0f, 0.58f,
                 0.38f, UI_COL_TEXT_DIM, C2D_AlignCenter);

    /* Scrollbar vertical proporcional */
    const float sb_x = 385.0f;
    const float sb_y = 52.0f;
    const float sb_w = 7.0f;
    const float sb_h = 166.0f;
    ui_draw_inset_panel(sb_x, sb_y, sb_w, sb_h, 0.45f);

    if (count > 0) {
        float ratio = (count <= visible) ? 1.0f : ((float)visible / (float)count);
        float thumb_h = sb_h * ratio;
        if (thumb_h < 18.0f) {
            thumb_h = 18.0f;
        }
        float max_scroll = (count > visible) ? (float)(count - visible) : 1.0f;
        float norm = (count > visible) ? (app->ui.list_scroll_smooth[sec] / max_scroll) : 0.0f;
        if (norm < 0.0f) {
            norm = 0.0f;
        } else if (norm > 1.0f) {
            norm = 1.0f;
        }
        float thumb_y = sb_y + (sb_h - thumb_h) * norm;
        ui_draw_glossy_bar(sb_x + 1.0f, thumb_y, sb_w - 2.0f, thumb_h, 0.48f,
                           theme->accent_hi, theme->accent_dark);
    }
}

static void draw_settings_summary(const AppState* app, const UiThemePalette* theme) {
    ui_draw_bevel_panel(14.0f, 30.0f, 372.0f, 198.0f, 0.20f,
                        UI_COL_PANEL_TOP, UI_COL_PANEL_BOT);

    ui_draw_text(app->text_buf, "Configuración de Tema, Controles & Bolsillo",
                 26.0f, 39.0f, 0.30f, 0.48f, UI_COL_TEXT, C2D_AlignLeft);
    C2D_DrawRectSolid(26.0f, 60.0f, 0.28f, 348.0f, 1.0f, theme->accent);

    /* Fila de vista previa del tema activo */
    const bool on_theme = (app->settings.cursor_row == 0);
    ui_draw_inset_panel(26.0f, 67.0f, 348.0f, 28.0f, 0.25f);
    if (on_theme) {
        C2D_DrawRectSolid(26.0f, 67.0f, 0.27f, 348.0f, 1.0f, theme->accent_hi);
        C2D_DrawRectSolid(26.0f, 94.0f, 0.27f, 348.0f, 1.0f, theme->accent_hi);
    }
    char line[80];
    snprintf(line, sizeof(line), "Tema activo: %s", theme->name);
    ui_draw_text(app->text_buf, line, 36.0f, 73.0f, 0.32f, 0.44f,
                 on_theme ? theme->accent_hi : UI_COL_TEXT, C2D_AlignLeft);
    ui_draw_glossy_bar(278.0f, 72.0f, 86.0f, 18.0f, 0.30f,
                       theme->accent_hi, theme->accent_dark);

    /* Resumen de gatillo */
    TriggerId trig = TRIG_L;
    bool is_long = false;
    if (app->settings.cursor_row >= 1) {
        int idx = app->settings.cursor_row - 1;
        trig = (TriggerId)(idx / 2);
        is_long = (idx % 2) != 0;
        snprintf(line, sizeof(line), "Gatillo seleccionado: %s (%s)",
                 controls_trigger_name(trig),
                 is_long ? "Pulsación larga" : "Pulsación corta");
    } else {
        snprintf(line, sizeof(line), "Vista previa de gatillo: %s (usa Cruceta abajo)",
                 controls_trigger_name(trig));
    }
    ui_draw_text(app->text_buf, line, 26.0f, 103.0f, 0.30f, 0.40f,
                 theme->accent_hi, C2D_AlignLeft);

    ui_draw_inset_panel(26.0f, 123.0f, 348.0f, 44.0f, 0.25f);
    snprintf(line, sizeof(line), "Corta : %s",
             controls_action_name(app->controls_cfg.bindings[trig].short_press));
    ui_draw_text(app->text_buf, line, 36.0f, 127.0f, 0.32f, 0.42f,
                 (!on_theme && !is_long) ? UI_COL_OK : UI_COL_TEXT, C2D_AlignLeft);
    snprintf(line, sizeof(line), "Larga : %s",
             controls_action_name(app->controls_cfg.bindings[trig].long_press));
    ui_draw_text(app->text_buf, line, 36.0f, 146.0f, 0.32f, 0.42f,
                 (!on_theme && is_long) ? UI_COL_OK : UI_COL_TEXT, C2D_AlignLeft);

    snprintf(line, sizeof(line), "Umbral pulsación larga: %llu ms",
             (unsigned long long)app->controls_cfg.long_press_ms);
    ui_draw_text(app->text_buf, line, 26.0f, 174.0f, 0.30f, 0.39f,
                 UI_COL_TEXT_DIM, C2D_AlignLeft);

    snprintf(line, sizeof(line), "Audio tapa cerrada: %s  |  aptSleep: %s",
             app->config.allow_lid_closed_audio ? "Sí" : "No",
             app->sleep_blocked ? "Bloqueado" : "Normal");
    ui_draw_text(app->text_buf, line, 26.0f, 192.0f, 0.30f, 0.37f,
                 app->pocket_mode ? UI_COL_WARN : UI_COL_TEXT_DIM, C2D_AlignLeft);

    char dir_fit[48];
    truncate_for_list(app->text_buf, app->config.music_dir, 0.36f, 200.0f,
                      dir_fit, sizeof(dir_fit));
    char sd_line[96];
    snprintf(sd_line, sizeof(sd_line), "GSPLCD: %s  |  Carpeta SD: %s",
             app->status.gsplcd_ready ? "Activo" : "No disp.",
             dir_fit);
    ui_draw_text(app->text_buf, sd_line, 26.0f, 208.0f, 0.30f, 0.36f,
                 UI_COL_TEXT_DIM, C2D_AlignLeft);
}

void ui_top_render(const AppState* app) {
    const UiThemePalette* theme = ui_theme_get(app->settings.theme_id);

    C2D_TargetClear(app->top, UI_COL_BG_TOP_BOT);
    C2D_SceneBegin(app->top);

    /* Degradado de chasis grafito */
    C2D_DrawRectangle(0.0f, 0.0f, 0.0f, TOP_SCREEN_WIDTH, TOP_SCREEN_HEIGHT,
                      UI_COL_BG_TOP, UI_COL_BG_TOP,
                      UI_COL_BG_TOP_BOT, UI_COL_BG_TOP_BOT);

    if (app->ui.section == SEC_SETTINGS) {
        draw_settings_summary(app, theme);
    } else if (app->ui.section == SEC_MUSIC &&
               app->ui.music_subview == MUSIC_VIEW_NOW_PLAYING) {
        draw_now_playing(app, theme);
    } else {
        draw_section_list(app, theme);
    }

    draw_status_bar(app, theme);
}
