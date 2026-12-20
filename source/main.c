#include "app_state.h"
#include "audio_engine.h"
#include "config.h"
#include "controls.h"
#include "library_sd.h"
#include "navidrome.h"
#include "net_client.h"
#include "ui_theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void clear_cover_texture(AppState* app) {
    if (app != NULL && app->player.cover_tex_loaded) {
        C3D_TexDelete(&app->player.cover_tex);
        app->player.cover_tex_loaded = false;
        app->player.cover_tex_id[0] = '\0';
    }
}

static bool play_track_info(AppState* app, const TrackInfo* t, MediaSource src, int index) {
    if (app == NULL || t == NULL) {
        return false;
    }

    app->player.active_track = *t;
    app->player.has_active_track = true;
    app->player.current_source = src;
    app->player.current_track = index;
    app->player.elapsed_sec = 0.0f;
    app->player.marquee_offset_px = 0.0f;
    app->player.marquee_wait_sec = 1.2f;
    app->player.marquee_wrap_px = 0.0f;

    if (!audio_engine_is_available(&app->audio)) {
        app->player.playing = false;
        app_show_toast(app, audio_engine_error(&app->audio), true);
        return false;
    }

    if (src == SRC_NAVIDROME) {
        char url[768];
        AudioFormat fmt_hint = AUDIO_FMT_FLAC;
        navidrome_build_stream_url(&app->config.navidrome, t->navidrome_id,
                                   url, sizeof(url), &fmt_hint);
        if (url[0] == '\0') {
            app->player.playing = false;
            app_show_toast(app, "URL de streaming inválida", true);
            return false;
        }
        if (t->cover_art_id[0] != '\0') {
            if (!app->player.cover_tex_loaded ||
                strcmp(app->player.cover_tex_id, t->cover_art_id) != 0) {
                clear_cover_texture(app);
                navidrome_request_cover(&app->config, t->cover_art_id);
            }
        } else {
            clear_cover_texture(app);
        }
        app->player.buffering = true;
        bool ok = audio_engine_play_stream(&app->audio, url, fmt_hint,
                                           app->config.navidrome.allow_insecure_tls,
                                           t->duration_sec);
        app->player.playing = ok;
        return ok;
    }

    clear_cover_texture(app);
    app->player.buffering = false;
    bool ok = audio_engine_play_file(&app->audio, t->path);
    app->player.playing = ok;
    return ok;
}

static void init_preview_lists(AppState* app) {
    app->photo_items[0] = (ListEntry){"Atardecer.png", "400x240 · SD", "PNG"};
    app->photo_items[1] = (ListEntry){"Ciudad_Noche.png", "400x240 · SD", "PNG"};
    app->photo_items[2] = (ListEntry){"Setup_Retro.png", "400x240 · SD", "PNG"};
    app->photo_items[3] = (ListEntry){"Playa_Aero.png", "400x240 · SD", "PNG"};
    app->photo_count = 4;

    app->video_items[0] = (ListEntry){"Demo_Intro.mp4", "H.264 400x240 · 24fps", "MVD"};
    app->video_items[1] = (ListEntry){"Visual_Loop.mp4", "H.264 400x240 · 30fps", "MVD"};
    app->video_items[2] = (ListEntry){"Retro_Spot.mp4", "H.264 320x240 · 24fps", "MVD"};
    app->video_count = 3;

    app->camera_items[0] = (ListEntry){"Cámara Exterior", "400x240 · Estándar", "CAMU"};
    app->camera_items[1] = (ListEntry){"Cámara Interior", "320x240 · Selfie", "CAMU"};
    app->camera_items[2] = (ListEntry){"Modo 3D Estéreo", "Doble sensor externo", "CAMU"};
    app->camera_count = 3;
}

static u32 next_rand(PlayerState* p) {
    u32 x = p->rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    p->rng_state = x;
    return x;
}

void app_show_toast(AppState* app, const char* msg, bool is_hold) {
    if (app == NULL || msg == NULL) {
        return;
    }
    snprintf(app->ui.toast_text, sizeof(app->ui.toast_text), "%s", msg);
    app->ui.toast_timer = 2.4f;
    app->ui.toast_is_hold = is_hold;
}

void app_rescan_library(AppState* app) {
    if (app == NULL || app->player.tracks == NULL) {
        return;
    }

    int found = library_sd_scan(app->config.music_dir,
                                app->player.tracks,
                                app->player.track_capacity);
    app->player.track_count = found;
    app->player.current_track = 0;
    app->player.elapsed_sec = 0.0f;
    app->player.marquee_offset_px = 0.0f;
    app->player.marquee_wait_sec = 1.2f;
    app->player.marquee_wrap_px = 0.0f;
    app->ui.list_cursor[SEC_MUSIC] = 0;
    app->ui.list_scroll[SEC_MUSIC] = 0.0f;
    app->ui.list_scroll_smooth[SEC_MUSIC] = 0.0f;

    if (found > 0) {
        char msg[64];
        snprintf(msg, sizeof(msg), "Biblioteca SD: %d pista%s",
                 found, found == 1 ? "" : "s");
        app_show_toast(app, msg, false);
    } else {
        app_show_toast(app, "Sin audio en SD (FLAC/MP3/WAV/OGG)", false);
    }
}

void app_select_track(AppState* app, int index) {
    if (app == NULL) {
        return;
    }

    if (app->ui.section == SEC_NAVIDROME && app->navi_subview == NAVI_VIEW_SONGS) {
        if (app->player.navidrome_count <= 0 || app->player.navidrome_tracks == NULL) {
            app_show_toast(app, "No hay canciones en el álbum", false);
            return;
        }
        if (index < 0) {
            index = app->player.navidrome_count - 1;
        } else if (index >= app->player.navidrome_count) {
            index = 0;
        }
        play_track_info(app, &app->player.navidrome_tracks[index], SRC_NAVIDROME, index);
        return;
    }

    if (app->player.track_count <= 0) {
        app_show_toast(app, "No hay pistas en la SD", false);
        return;
    }

    if (index < 0) {
        index = app->player.track_count - 1;
    } else if (index >= app->player.track_count) {
        index = 0;
    }

    play_track_info(app, &app->player.tracks[index], SRC_SD, index);
}

int app_get_section_item_count(const AppState* app, AppSection sec) {
    if (app == NULL) {
        return 0;
    }
    switch (sec) {
        case SEC_MUSIC:
            return app->player.track_count;
        case SEC_NAVIDROME:
            return (app->navi_subview == NAVI_VIEW_SONGS)
                       ? app->player.navidrome_count
                       : app->navi_album_count;
        case SEC_PHOTOS:    return app->photo_count;
        case SEC_VIDEO:     return app->video_count;
        case SEC_CAMERA:    return app->camera_count;
        case SEC_SETTINGS:  return 1 + TRIG_COUNT * 2;
        default:            return 0;
    }
}

static void advance_track(AppState* app, int dir, bool from_auto_end) {
    PlayerState* p = &app->player;
    const bool is_navi = (p->current_source == SRC_NAVIDROME);
    TrackInfo* list = is_navi ? p->navidrome_tracks : p->tracks;
    int count = is_navi ? p->navidrome_count : p->track_count;

    if (list == NULL || count <= 0) {
        audio_engine_stop(&app->audio);
        p->playing = false;
        return;
    }

    if (from_auto_end && p->repeat == REPEAT_ONE) {
        play_track_info(app, &list[p->current_track], p->current_source, p->current_track);
        return;
    }

    if (p->shuffle && count > 1) {
        int next = p->current_track;
        for (int tries = 0; tries < 4 && next == p->current_track; tries++) {
            next = (int)(next_rand(p) % (u32)count);
        }
        play_track_info(app, &list[next], p->current_source, next);
        return;
    }

    int next = p->current_track + dir;
    if (next >= count) {
        if (from_auto_end && p->repeat == REPEAT_OFF) {
            audio_engine_stop(&app->audio);
            p->playing = false;
            p->elapsed_sec = list[p->current_track].duration_sec;
            app_show_toast(app, "Fin de la lista", false);
            return;
        }
        next = 0;
    } else if (next < 0) {
        next = count - 1;
    }
    play_track_info(app, &list[next], p->current_source, next);
}

void app_execute_action(AppState* app, MusicAction action) {
    if (app == NULL) {
        return;
    }
    PlayerState* p = &app->player;
    char msg[64];

    switch (action) {
        case ACT_PLAY_PAUSE:
            if (!p->has_active_track && p->track_count <= 0) {
                app_show_toast(app, "No hay pistas disponibles", false);
                break;
            }
            if (!audio_engine_is_available(&app->audio)) {
                app_show_toast(app, audio_engine_error(&app->audio), true);
                break;
            }
            {
                AudioPlaybackSnapshot snap;
                audio_engine_poll_state(&app->audio, &snap);
                if (!snap.playing) {
                    if (p->has_active_track) {
                        play_track_info(app, &p->active_track, p->current_source, p->current_track);
                    } else {
                        app_select_track(app, p->current_track);
                    }
                    app_show_toast(app, "Reproduciendo", false);
                } else {
                    audio_engine_toggle_pause(&app->audio);
                    p->playing = snap.paused;
                    app_show_toast(app, p->playing ? "Reproduciendo" : "Pausa", false);
                }
            }
            break;

        case ACT_NEXT_TRACK:
            if (!p->has_active_track && p->track_count <= 0) {
                app_show_toast(app, "No hay pistas disponibles", false);
                break;
            }
            advance_track(app, 1, false);
            if (p->has_active_track) {
                snprintf(msg, sizeof(msg), "Siguiente: %.50s", p->active_track.title);
                app_show_toast(app, msg, false);
            }
            break;

        case ACT_PREV_TRACK:
            if (!p->has_active_track && p->track_count <= 0) {
                app_show_toast(app, "No hay pistas disponibles", false);
                break;
            }
            if (p->current_source == SRC_SD && p->elapsed_sec > 4.0f) {
                audio_engine_seek_relative(&app->audio, -p->elapsed_sec);
                p->elapsed_sec = 0.0f;
                app_show_toast(app, "Inicio de pista", false);
            } else {
                advance_track(app, -1, false);
                if (p->has_active_track) {
                    snprintf(msg, sizeof(msg), "Anterior: %.50s", p->active_track.title);
                    app_show_toast(app, msg, false);
                }
            }
            break;

        case ACT_SEEK_FWD_10S:
            if (p->track_count <= 0) {
                break;
            }
            audio_engine_seek_relative(&app->audio, 10.0f);
            app_show_toast(app, "Adelantar +10 s", false);
            break;

        case ACT_SEEK_BACK_10S:
            if (p->track_count <= 0) {
                break;
            }
            audio_engine_seek_relative(&app->audio, -10.0f);
            app_show_toast(app, "Retroceder -10 s", false);
            break;

        case ACT_TOGGLE_SHUFFLE:
            p->shuffle = !p->shuffle;
            app_show_toast(app, p->shuffle ? "Shuffle activado" : "Shuffle desactivado", false);
            break;

        case ACT_CYCLE_REPEAT:
            if (p->repeat == REPEAT_OFF) {
                p->repeat = REPEAT_ALL;
                app_show_toast(app, "Repeat: TODO", false);
            } else if (p->repeat == REPEAT_ALL) {
                p->repeat = REPEAT_ONE;
                app_show_toast(app, "Repeat: UNA PISTA", false);
            } else {
                p->repeat = REPEAT_OFF;
                app_show_toast(app, "Repeat: OFF", false);
            }
            break;

        case ACT_TOGGLE_STAR:
            if (p->has_active_track && p->current_source == SRC_NAVIDROME &&
                p->active_track.navidrome_id[0] != '\0') {
                bool new_star = !p->active_track.starred;
                p->active_track.starred = new_star;
                if (p->current_track >= 0 && p->current_track < p->navidrome_count) {
                    p->navidrome_tracks[p->current_track].starred = new_star;
                }
                navidrome_request_star(&app->config,
                                       p->active_track.navidrome_id,
                                       new_star);
                app_show_toast(app,
                               new_star ? "Sincronizando favorita..."
                                        : "Quitando favorita...",
                               false);
                break;
            }
            if (p->track_count <= 0) {
                break;
            }
            p->tracks[p->current_track].starred = !p->tracks[p->current_track].starred;
            if (p->has_active_track && p->current_source == SRC_SD) {
                p->active_track.starred = p->tracks[p->current_track].starred;
            }
            app_show_toast(app,
                           p->tracks[p->current_track].starred
                               ? "Añadida a favoritas"
                               : "Quitada de favoritas",
                           false);
            break;

        case ACT_TOGGLE_POCKET_MODE:
            controls_set_pocket_mode(app, !app->pocket_mode);
            break;

        case ACT_MUTE:
            p->muted = !p->muted;
            audio_engine_set_mute(&app->audio, p->muted);
            app_show_toast(app, p->muted ? "Silenciado (MUTE)" : "Audio activado", false);
            break;

        default:
            break;
    }
}

static void poll_system_status(AppState* app) {
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    if (tm_info != NULL) {
        app->status.hour = tm_info->tm_hour;
        app->status.minute = tm_info->tm_min;
    }

    if (app->status.ptm_ready) {
        u8 batt = 0;
        u8 charging = 0;
        if (R_SUCCEEDED(PTMU_GetBatteryLevel(&batt))) {
            app->status.battery_level = batt > 5 ? 5 : batt;
        } else {
            app->status.battery_level = 4;
        }
        if (R_SUCCEEDED(PTMU_GetBatteryChargeState(&charging))) {
            app->status.battery_charging = (charging != 0);
        } else {
            app->status.battery_charging = false;
        }
    } else {
        app->status.battery_level = 4;
        app->status.battery_charging = false;
    }

    if (app->status.ac_ready) {
        u32 wifi_status = 0;
        if (R_SUCCEEDED(ACU_GetWifiStatus(&wifi_status))) {
            app->status.wifi_connected = (wifi_status != 0);
            app->status.wifi_strength = osGetWifiStrength();
            if (app->status.wifi_strength > 3) {
                app->status.wifi_strength = 3;
            }
        } else {
            app->status.wifi_connected = false;
            app->status.wifi_strength = 0;
        }
    } else {
        app->status.wifi_connected = false;
        app->status.wifi_strength = 0;
    }
}

static aptHookCookie s_apt_hook_cookie;

/* Abrir y cerrar gsp::Lcd en cada transición para no retenerlo frente al menú HOME */
static void set_lcd_backlight(bool on) {
    if (R_FAILED(gspLcdInit())) {
        return;
    }
    if (on) {
        GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTH);
    } else {
        GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTH);
    }
    gspLcdExit();
}

static void app_apt_hook(APT_HookType hook, void* param) {
    AppState* app = (AppState*)param;
    if (app == NULL) {
        return;
    }

    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP) {
        /* Encender retroiluminación antes de ceder primer plano para no dejar HOME a oscuras */
        if (app->lcd_powered_off) {
            set_lcd_backlight(true);
            app->lcd_powered_off = false;
        }
    }

    if (hook == APTHOOK_ONSUSPEND) {
        /* Solo pausar cuando el usuario sale al menú HOME, nunca en APTHOOK_ONSLEEP. */
        if (app->player.playing) {
            audio_engine_set_paused(&app->audio, true);
        }
    }
}

static void update_pocket_and_power(AppState* app, float dt,
                                    const AudioPlaybackSnapshot* snap) {
    const u64 now_ms = osGetTime();
    bool closed = app->lid_closed;

    if (app->status.ptm_ready) {
        u8 shell = 1;
        if (R_SUCCEEDED(PTMU_GetShellState(&shell))) {
            closed = (shell == 0);
        }
    }

    if (closed != app->lid_closed) {
        app->lid_closed = closed;
        app->lid_changed_ms = now_ms;
    }

    const bool track_loaded = snap->playing;
    const bool audio_active = (snap->playing && !snap->paused);

    if (audio_active) {
        app->pause_idle_sec = 0.0f;
    } else if (track_loaded && snap->paused) {
        app->pause_idle_sec += dt;
    } else {
        app->pause_idle_sec = 0.0f;
    }

    /* Gracia en pausa para poder pausar y despausar con ZL sin abrir la consola */
    const bool pause_grace =
        (app->config.pause_sleep_timeout_sec == 0) ||
        (app->pause_idle_sec < (float)app->config.pause_sleep_timeout_sec);

    /* aptSetSleepAllowed depende de la reproducción/gracia en pausa y config (independiente de HOLD) */
    const bool should_block_sleep =
        app->config.allow_lid_closed_audio &&
        track_loaded &&
        (audio_active || pause_grace);

    if (should_block_sleep != app->sleep_blocked) {
        aptSetSleepAllowed(!should_block_sleep);
        app->sleep_blocked = should_block_sleep;
    }

    /* Apagar retroiluminación solo con la tapa físicamente cerrada y wake activo */
    const bool want_lcd_off =
        app->pocket_lcd_off_enabled &&
        app->lid_closed &&
        should_block_sleep;

    if (want_lcd_off != app->lcd_powered_off) {
        set_lcd_backlight(!want_lcd_off);
        app->lcd_powered_off = want_lcd_off;
    }

    /* Mantener salida por parlantes (o audífonos si están insertados) con la tapa cerrada */
    if ((app->lid_closed || (now_ms - app->lid_changed_ms < 3000ULL)) &&
        (now_ms - app->last_route_check_ms >= 500ULL)) {
        app->last_route_check_ms = now_ms;
        audio_engine_route_for_lid(app->lid_closed);
    }
}

static void update_audio_and_ui(AppState* app, float dt, AudioPlaybackSnapshot* out_snap) {
    PlayerState* p = &app->player;

    app->ui.anim_time += dt;

    if (app->ui.toast_timer > 0.0f) {
        app->ui.toast_timer -= dt;
        if (app->ui.toast_timer < 0.0f) {
            app->ui.toast_timer = 0.0f;
        }
    }

    audio_engine_poll_state(&app->audio, out_snap);
    p->buffering = out_snap->buffering;

    if (out_snap->playing) {
        p->playing = !out_snap->paused;
        p->elapsed_sec = out_snap->elapsed_sec;
        if (out_snap->duration_sec > 0.0f) {
            if (p->has_active_track) {
                p->active_track.duration_sec = out_snap->duration_sec;
            }
            if (p->current_source == SRC_SD && p->track_count > 0) {
                p->tracks[p->current_track].duration_sec = out_snap->duration_sec;
            }
        }
    } else if (out_snap->eof_reached && (p->has_active_track || p->track_count > 0)) {
        advance_track(app, 1, true);
    } else if (!audio_engine_is_available(&app->audio)) {
        p->playing = false;
    }

    /* Visualizador de 20 barras alimentado por energía PCM real con caída suave */
    const float attack = 1.0f - expf(-26.0f * dt);
    const float decay  = 1.0f - expf(-7.5f * dt);
    for (int i = 0; i < EQ_BAR_COUNT; i++) {
        float target = (p->playing && !p->muted) ? out_snap->eq_levels[i] : 0.0f;
        if (target > p->eq_bars[i]) {
            p->eq_bars[i] += (target - p->eq_bars[i]) * attack;
        } else {
            p->eq_bars[i] += (target - p->eq_bars[i]) * decay;
        }
        if (p->eq_bars[i] > p->eq_peaks[i]) {
            p->eq_peaks[i] = p->eq_bars[i];
        } else {
            p->eq_peaks[i] -= 0.42f * dt;
            if (p->eq_peaks[i] < p->eq_bars[i]) {
                p->eq_peaks[i] = p->eq_bars[i];
            }
        }
    }

    /* Desplazamiento horizontal (marquee) del título */
    if (p->marquee_wait_sec > 0.0f) {
        p->marquee_wait_sec -= dt;
    } else {
        p->marquee_offset_px += 36.0f * dt;
        if (p->marquee_wrap_px > 0.0f && p->marquee_offset_px >= p->marquee_wrap_px) {
            p->marquee_offset_px -= p->marquee_wrap_px;
        }
    }

    /* Scroll suave de listas */
    const float lerp = 1.0f - expf(-16.0f * dt);
    for (int s = 0; s < (int)SEC_COUNT; s++) {
        app->ui.list_scroll_smooth[s] +=
            (app->ui.list_scroll[s] - app->ui.list_scroll_smooth[s]) * lerp;
    }

    /* Sondeo periódico de hora, batería y Wi-Fi */
    app->status.poll_timer -= dt;
    if (app->status.poll_timer <= 0.0f) {
        poll_system_status(app);
        app->status.poll_timer = 1.0f;
    }
}

static bool app_init(AppState* app) {
    memset(app, 0, sizeof(*app));
    app->ui.pressed_btn = BTN_NONE;
    app->player.rng_state = 0x3A7C91E5u;
    app->player.repeat = REPEAT_ALL;

    osSetSpeedupEnable(true);
    gfxInitDefault();

    app->status.ptm_ready    = R_SUCCEEDED(ptmuInit());
    app->status.ac_ready     = R_SUCCEEDED(acInit());
    app->status.gsplcd_ready = true; /* gsp::Lcd se abre/cierra bajo demanda en set_lcd_backlight */

    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
        if (app->status.ac_ready) acExit();
        if (app->status.ptm_ready) ptmuExit();
        gfxExit();
        return false;
    }

    if (!C2D_Init(C2D_DEFAULT_MAX_OBJECTS)) {
        C3D_Fini();
        if (app->status.ac_ready) acExit();
        if (app->status.ptm_ready) ptmuExit();
        gfxExit();
        return false;
    }

    C2D_Prepare();

    app->top      = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    app->bottom   = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    app->text_buf = C2D_TextBufNew(TEXT_BUF_CAPACITY);
    app->player.tracks = (TrackInfo*)calloc(MAX_LIBRARY_TRACKS, sizeof(TrackInfo));
    app->player.navidrome_tracks = (TrackInfo*)calloc(MAX_NAVI_SONGS, sizeof(TrackInfo));
    app->navi_albums = (NavidromeAlbum*)calloc(MAX_NAVI_ALBUMS, sizeof(NavidromeAlbum));
    app->player.track_capacity = MAX_LIBRARY_TRACKS;

    if (app->top == NULL || app->bottom == NULL ||
        app->text_buf == NULL || app->player.tracks == NULL ||
        app->player.navidrome_tracks == NULL || app->navi_albums == NULL) {
        if (app->navi_albums != NULL) {
            free(app->navi_albums);
            app->navi_albums = NULL;
        }
        if (app->player.navidrome_tracks != NULL) {
            free(app->player.navidrome_tracks);
            app->player.navidrome_tracks = NULL;
        }
        if (app->player.tracks != NULL) {
            free(app->player.tracks);
            app->player.tracks = NULL;
        }
        if (app->text_buf != NULL) {
            C2D_TextBufDelete(app->text_buf);
            app->text_buf = NULL;
        }
        C2D_Fini();
        C3D_Fini();
        if (app->status.ac_ready) acExit();
        if (app->status.ptm_ready) ptmuExit();
        gfxExit();
        return false;
    }

    /* Cargar configuración persistida (crea sdmc:/3ds/3MediaDS/config.json si falta) */
    config_load(app);
    init_preview_lists(app);

    /* Red y cliente Navidrome / Subsonic (no bloquean el inicio si no hay Wi-Fi) */
    net_client_init();
    navidrome_init();

    app->ui.section             = SEC_MUSIC;
    app->ui.music_subview       = MUSIC_VIEW_NOW_PLAYING;
    app->settings.cursor_row    = 0;
    app->pocket_mode            = false;
    app->pocket_lcd_off_enabled = true; /* Retroiluminación real GSPLCD en Fase 2 */
    app->lcd_powered_off        = false;
    app->sleep_blocked          = false;
    app->lid_closed             = false;
    app->running                = true;

    bool dsp_ok = audio_engine_init(&app->audio);
    audio_engine_remember_output_route();
    app_rescan_library(app);

    if (!dsp_ok) {
        app_show_toast(app, audio_engine_error(&app->audio), true);
    }

    poll_system_status(app);
    app->status.poll_timer = 1.0f;

    aptHook(&s_apt_hook_cookie, app_apt_hook, app);
    return true;
}

static void app_shutdown(AppState* app) {
    aptUnhook(&s_apt_hook_cookie);

    /* Restaurar siempre retroiluminación, ruta de audio y suspensión al salir */
    set_lcd_backlight(true);
    app->lcd_powered_off = false;
    audio_engine_restore_output_route();
    aptSetSleepAllowed(true);
    app->sleep_blocked = false;
    app->pocket_mode = false;

    audio_engine_shutdown(&app->audio);
    navidrome_shutdown();
    net_client_shutdown();
    clear_cover_texture(app);

    if (app->navi_albums != NULL) {
        free(app->navi_albums);
        app->navi_albums = NULL;
    }
    if (app->player.navidrome_tracks != NULL) {
        free(app->player.navidrome_tracks);
        app->player.navidrome_tracks = NULL;
    }
    if (app->player.tracks != NULL) {
        free(app->player.tracks);
        app->player.tracks = NULL;
    }
    app->player.track_count = 0;

    if (app->text_buf != NULL) {
        C2D_TextBufDelete(app->text_buf);
        app->text_buf = NULL;
    }

    app->top = NULL;
    app->bottom = NULL;
    app->running = false;

    C2D_Fini();
    C3D_Fini();

    if (app->status.ac_ready) {
        acExit();
        app->status.ac_ready = false;
    }
    if (app->status.ptm_ready) {
        ptmuExit();
        app->status.ptm_ready = false;
    }

    gfxExit();
}

int main(void) {
    AppState* app = (AppState*)calloc(1, sizeof(AppState));
    if (app == NULL) {
        return 1;
    }

    if (!app_init(app)) {
        free(app);
        return 1;
    }

    u64 prev_ms = osGetTime();

    while (aptMainLoop() && app->running) {
        u64 now_ms = osGetTime();
        float dt = (float)(now_ms - prev_ms) * 0.001f;
        prev_ms = now_ms;
        if (dt < 0.001f) {
            dt = 0.001f;
        } else if (dt > 0.05f) {
            dt = 0.05f;
        }

        controls_update(app, dt);
        navidrome_poll_ui(app);

        AudioPlaybackSnapshot snap;
        update_audio_and_ui(app, dt, &snap);
        update_pocket_and_power(app, dt, &snap);

        /* Ahorrar batería omitiendo el renderizado pesado cuando las pantallas están apagadas */
        if (app->lcd_powered_off) {
            gspWaitForVBlank();
            continue;
        }

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(app->text_buf);

        if (app->player.has_active_track || app->player.track_count > 0) {
            const TrackInfo* cur = app->player.has_active_track
                                       ? &app->player.active_track
                                       : &app->player.tracks[app->player.current_track];
            float tw = ui_measure_text_width(app->text_buf, cur->title, 0.62f);
            app->player.marquee_wrap_px = (tw > 244.0f) ? (tw + 40.0f) : 0.0f;
            if (app->player.marquee_wrap_px <= 0.0f) {
                app->player.marquee_offset_px = 0.0f;
            }
            C2D_TextBufClear(app->text_buf);
        } else {
            app->player.marquee_wrap_px = 0.0f;
            app->player.marquee_offset_px = 0.0f;
        }

        ui_top_render(app);
        ui_bottom_render(app);
        C3D_FrameEnd(0);
    }

    app_shutdown(app);
    free(app);
    return 0;
}
