#ifndef APP_STATE_H
#define APP_STATE_H

#include <3ds.h>
#include <citro2d.h>
#include <citro3d.h>
#include <stdbool.h>
#include <stdint.h>

#include "audio_engine.h"
#include "config.h"
#include "library_sd.h"
#include "navidrome.h"
#include "ui_theme.h"

#define APP_NAME             "3MediaDS"
#define APP_PHASE            "Fase 2"

#define TOP_SCREEN_WIDTH     400.0f
#define TOP_SCREEN_HEIGHT    240.0f
#define BOTTOM_SCREEN_WIDTH  320.0f
#define BOTTOM_SCREEN_HEIGHT 240.0f

#define EQ_BAR_COUNT         AUDIO_EQ_BARS
#define MAX_LIST_ITEMS       8
#define TEXT_BUF_CAPACITY    4096

typedef enum {
    SEC_MUSIC = 0,
    SEC_NAVIDROME,
    SEC_PHOTOS,
    SEC_VIDEO,
    SEC_CAMERA,
    SEC_SETTINGS,
    SEC_COUNT
} AppSection;

typedef enum {
    MUSIC_VIEW_NOW_PLAYING = 0,
    MUSIC_VIEW_LIST
} MusicSubview;

typedef enum {
    REPEAT_OFF = 0,
    REPEAT_ALL,
    REPEAT_ONE
} RepeatMode;

typedef enum {
    ACT_PLAY_PAUSE = 0,
    ACT_NEXT_TRACK,
    ACT_PREV_TRACK,
    ACT_SEEK_FWD_10S,
    ACT_SEEK_BACK_10S,
    ACT_TOGGLE_SHUFFLE,
    ACT_CYCLE_REPEAT,
    ACT_TOGGLE_STAR,
    ACT_TOGGLE_POCKET_MODE,
    ACT_MUTE,
    ACT_COUNT
} MusicAction;

typedef enum {
    TRIG_L = 0,
    TRIG_R,
    TRIG_ZL,
    TRIG_ZR,
    TRIG_COUNT
} TriggerId;

typedef struct {
    MusicAction short_press;
    MusicAction long_press;
} TriggerBinding;

typedef struct {
    TriggerBinding bindings[TRIG_COUNT];
    u64            long_press_ms;
} ControlsConfig;

typedef struct {
    bool held;
    bool long_fired;
    u64  press_time_ms;
} TriggerRuntime;

typedef struct {
    const char* title;
    const char* subtitle;
    const char* tag;
} ListEntry;

typedef struct {
    int   hour;
    int   minute;
    u8    battery_level;     /* 0..5 */
    bool  battery_charging;
    u8    wifi_strength;     /* 0..3 */
    bool  wifi_connected;
    bool  ptm_ready;
    bool  ac_ready;
    bool  gsplcd_ready;
    float poll_timer;
} SystemStatus;

typedef struct {
    TrackInfo*   tracks;
    int          track_capacity;
    int          track_count;
    TrackInfo*   navidrome_tracks;
    int          navidrome_count;
    int          current_track;
    MediaSource  current_source;
    TrackInfo    active_track;
    bool         has_active_track;
    bool         playing;
    bool         buffering;
    bool         muted;
    bool         shuffle;
    RepeatMode   repeat;
    float        elapsed_sec;
    float        eq_bars[EQ_BAR_COUNT];
    float        eq_peaks[EQ_BAR_COUNT];
    float        marquee_offset_px;
    float        marquee_wait_sec;
    float        marquee_wrap_px;
    u32          rng_state;

    /* Textura de carátula real en GPU (solo gestionada desde el hilo principal) */
    C3D_Tex      cover_tex;
    bool         cover_tex_loaded;
    char         cover_tex_id[64];
} PlayerState;

typedef struct {
    int     cursor_row;   /* 0 = selector de tema, 1..(TRIG_COUNT * 2) = gatillos corta/larga */
    ThemeId theme_id;
} SettingsState;

typedef enum {
    BTN_NONE = -1,
    BTN_PLAY_PAUSE = 0,
    BTN_PREV,
    BTN_NEXT,
    BTN_SHUFFLE,
    BTN_REPEAT,
    BTN_STAR,
    BTN_HOLD,
    BTN_TOGGLE_VIEW,
    BTN_COUNT
} PlayerButtonId;

typedef struct {
    AppSection     section;
    MusicSubview   music_subview;
    int            list_cursor[SEC_COUNT];
    float          list_scroll[SEC_COUNT];
    float          list_scroll_smooth[SEC_COUNT];
    PlayerButtonId pressed_btn;
    float          btn_flash_timer;
    char           toast_text[64];
    float          toast_timer;
    bool           toast_is_hold;
    float          anim_time;
    float          hold_notice_flash;
} UIState;

typedef struct AppState {
    C3D_RenderTarget* top;
    C3D_RenderTarget* bottom;
    C2D_TextBuf       text_buf;

    AppConfig         config;
    AudioEngine       audio;
    PlayerState       player;
    SystemStatus      status;
    ControlsConfig    controls_cfg;
    TriggerRuntime    triggers[TRIG_COUNT];
    SettingsState     settings;
    UIState           ui;

    ListEntry         photo_items[MAX_LIST_ITEMS];
    int               photo_count;
    ListEntry         video_items[MAX_LIST_ITEMS];
    int               video_count;
    ListEntry         camera_items[MAX_LIST_ITEMS];
    int               camera_count;

    /* Estado de navegación Navidrome (dos niveles: Álbumes -> Canciones) */
    NavidromeAlbum*   navi_albums;
    int               navi_album_count;
    int               navi_album_cursor;
    NavidromeSubview  navi_subview;
    bool              navi_loading;
    char              navi_album_title[96];
    char              navi_status_msg[96];

    bool              pocket_mode;
    bool              pocket_lcd_off_enabled;
    bool              lcd_powered_off;
    bool              sleep_blocked;
    bool              lid_closed;
    float             pause_idle_sec;
    u64               lid_changed_ms;
    u64               last_route_check_ms;
    bool              running;
} AppState;

/* Acciones del reproductor (ejecutadas por entradas fisicas o tactiles) */
void app_execute_action(AppState* app, MusicAction action);
void app_select_track(AppState* app, int index);
void app_rescan_library(AppState* app);
void app_show_toast(AppState* app, const char* msg, bool is_hold);
int  app_get_section_item_count(const AppState* app, AppSection sec);

/* Renderizado */
void ui_top_render(const AppState* app);
void ui_bottom_render(const AppState* app);

#endif /* APP_STATE_H */
