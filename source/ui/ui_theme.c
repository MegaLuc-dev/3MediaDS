#include "ui_theme.h"

#include <string.h>

static UiThemePalette s_themes[THEME_COUNT];
static bool s_initialized = false;

static void init_themes(void) {
    if (s_initialized) {
        return;
    }

    s_themes[THEME_BLUE] = (UiThemePalette){
        .id          = THEME_BLUE,
        .key         = "blue",
        .name        = "Azul Cobalto",
        .accent      = C2D_Color32(0x1E, 0xA7, 0xFF, 0xFF),
        .accent_hi   = C2D_Color32(0x66, 0xD9, 0xFF, 0xFF),
        .accent_dark = C2D_Color32(0x0B, 0x4B, 0x9E, 0xFF),
        .accent_soft = C2D_Color32(0x1E, 0x88, 0xE5, 0x7A),
        .eq_top      = C2D_Color32(0x66, 0xD9, 0xFF, 0xFF),
        .eq_bottom   = C2D_Color32(0x0B, 0x4B, 0x9E, 0xFF),
        .select_top  = C2D_Color32(0x1E, 0xA7, 0xFF, 0xFF),
        .select_bot  = C2D_Color32(0x0B, 0x4B, 0x9E, 0xFF),
        .badge_bg    = C2D_Color32(0x0E, 0x35, 0x62, 0xFF),
        .badge_fg    = C2D_Color32(0x70, 0xDC, 0xFF, 0xFF)
    };

    s_themes[THEME_GREEN] = (UiThemePalette){
        .id          = THEME_GREEN,
        .key         = "green",
        .name        = "Verde LCD",
        .accent      = C2D_Color32(0x2F, 0xE0, 0x70, 0xFF),
        .accent_hi   = C2D_Color32(0x7E, 0xFF, 0xA8, 0xFF),
        .accent_dark = C2D_Color32(0x0F, 0x5E, 0x30, 0xFF),
        .accent_soft = C2D_Color32(0x2F, 0xD0, 0x68, 0x7A),
        .eq_top      = C2D_Color32(0x88, 0xFF, 0xB0, 0xFF),
        .eq_bottom   = C2D_Color32(0x0F, 0x5E, 0x30, 0xFF),
        .select_top  = C2D_Color32(0x26, 0xC4, 0x62, 0xFF),
        .select_bot  = C2D_Color32(0x0E, 0x56, 0x2C, 0xFF),
        .badge_bg    = C2D_Color32(0x10, 0x42, 0x26, 0xFF),
        .badge_fg    = C2D_Color32(0x7E, 0xFF, 0xA8, 0xFF)
    };

    s_themes[THEME_RED] = (UiThemePalette){
        .id          = THEME_RED,
        .key         = "red",
        .name        = "Rojo Carmesí",
        .accent      = C2D_Color32(0xF0, 0x3E, 0x52, 0xFF),
        .accent_hi   = C2D_Color32(0xFF, 0x82, 0x90, 0xFF),
        .accent_dark = C2D_Color32(0x7A, 0x14, 0x22, 0xFF),
        .accent_soft = C2D_Color32(0xE0, 0x36, 0x4B, 0x7A),
        .eq_top      = C2D_Color32(0xFF, 0x8A, 0x98, 0xFF),
        .eq_bottom   = C2D_Color32(0x7A, 0x14, 0x22, 0xFF),
        .select_top  = C2D_Color32(0xE8, 0x3B, 0x4F, 0xFF),
        .select_bot  = C2D_Color32(0x72, 0x12, 0x20, 0xFF),
        .badge_bg    = C2D_Color32(0x52, 0x14, 0x20, 0xFF),
        .badge_fg    = C2D_Color32(0xFF, 0x90, 0x9E, 0xFF)
    };

    s_themes[THEME_ORANGE] = (UiThemePalette){
        .id          = THEME_ORANGE,
        .key         = "orange",
        .name        = "Naranja Walkman",
        .accent      = C2D_Color32(0xFF, 0x7E, 0x1F, 0xFF),
        .accent_hi   = C2D_Color32(0xFF, 0xB5, 0x6B, 0xFF),
        .accent_dark = C2D_Color32(0x8C, 0x38, 0x06, 0xFF),
        .accent_soft = C2D_Color32(0xF5, 0x74, 0x18, 0x7A),
        .eq_top      = C2D_Color32(0xFF, 0xBF, 0x73, 0xFF),
        .eq_bottom   = C2D_Color32(0x8C, 0x38, 0x06, 0xFF),
        .select_top  = C2D_Color32(0xF5, 0x76, 0x1A, 0xFF),
        .select_bot  = C2D_Color32(0x82, 0x34, 0x05, 0xFF),
        .badge_bg    = C2D_Color32(0x5A, 0x28, 0x0A, 0xFF),
        .badge_fg    = C2D_Color32(0xFF, 0xBC, 0x75, 0xFF)
    };

    s_themes[THEME_PURPLE] = (UiThemePalette){
        .id          = THEME_PURPLE,
        .key         = "purple",
        .name        = "Morado Neón",
        .accent      = C2D_Color32(0xA8, 0x55, 0xF7, 0xFF),
        .accent_hi   = C2D_Color32(0xD2, 0x9B, 0xFF, 0xFF),
        .accent_dark = C2D_Color32(0x4E, 0x1A, 0x85, 0xFF),
        .accent_soft = C2D_Color32(0x9A, 0x48, 0xEB, 0x7A),
        .eq_top      = C2D_Color32(0xD6, 0xA3, 0xFF, 0xFF),
        .eq_bottom   = C2D_Color32(0x4E, 0x1A, 0x85, 0xFF),
        .select_top  = C2D_Color32(0x9C, 0x4C, 0xEC, 0xFF),
        .select_bot  = C2D_Color32(0x47, 0x16, 0x7A, 0xFF),
        .badge_bg    = C2D_Color32(0x36, 0x17, 0x5A, 0xFF),
        .badge_fg    = C2D_Color32(0xD6, 0xA3, 0xFF, 0xFF)
    };

    s_themes[THEME_PINK] = (UiThemePalette){
        .id          = THEME_PINK,
        .key         = "pink",
        .name        = "Rosa Metálico",
        .accent      = C2D_Color32(0xF4, 0x4E, 0x9B, 0xFF),
        .accent_hi   = C2D_Color32(0xFF, 0x94, 0xC8, 0xFF),
        .accent_dark = C2D_Color32(0x82, 0x1A, 0x4C, 0xFF),
        .accent_soft = C2D_Color32(0xE8, 0x44, 0x90, 0x7A),
        .eq_top      = C2D_Color32(0xFF, 0x9C, 0xCC, 0xFF),
        .eq_bottom   = C2D_Color32(0x82, 0x1A, 0x4C, 0xFF),
        .select_top  = C2D_Color32(0xE6, 0x46, 0x92, 0xFF),
        .select_bot  = C2D_Color32(0x78, 0x16, 0x46, 0xFF),
        .badge_bg    = C2D_Color32(0x52, 0x16, 0x36, 0xFF),
        .badge_fg    = C2D_Color32(0xFF, 0x9C, 0xCC, 0xFF)
    };

    s_themes[THEME_CYAN] = (UiThemePalette){
        .id          = THEME_CYAN,
        .key         = "cyan",
        .name        = "Cian Aqua",
        .accent      = C2D_Color32(0x00, 0xD4, 0xE0, 0xFF),
        .accent_hi   = C2D_Color32(0x6E, 0xF3, 0xFA, 0xFF),
        .accent_dark = C2D_Color32(0x06, 0x5B, 0x6B, 0xFF),
        .accent_soft = C2D_Color32(0x00, 0xC4, 0xD4, 0x7A),
        .eq_top      = C2D_Color32(0x7A, 0xF7, 0xFC, 0xFF),
        .eq_bottom   = C2D_Color32(0x06, 0x5B, 0x6B, 0xFF),
        .select_top  = C2D_Color32(0x00, 0xBF, 0xCC, 0xFF),
        .select_bot  = C2D_Color32(0x06, 0x52, 0x61, 0xFF),
        .badge_bg    = C2D_Color32(0x08, 0x3E, 0x4B, 0xFF),
        .badge_fg    = C2D_Color32(0x7A, 0xF7, 0xFC, 0xFF)
    };

    s_themes[THEME_AMBER] = (UiThemePalette){
        .id          = THEME_AMBER,
        .key         = "amber",
        .name        = "Ámbar Retro",
        .accent      = C2D_Color32(0xFF, 0xB0, 0x20, 0xFF),
        .accent_hi   = C2D_Color32(0xFF, 0xD4, 0x70, 0xFF),
        .accent_dark = C2D_Color32(0x85, 0x4D, 0x06, 0xFF),
        .accent_soft = C2D_Color32(0xF0, 0xA2, 0x18, 0x7A),
        .eq_top      = C2D_Color32(0xFF, 0xDA, 0x7A, 0xFF),
        .eq_bottom   = C2D_Color32(0x85, 0x4D, 0x06, 0xFF),
        .select_top  = C2D_Color32(0xE8, 0x9C, 0x16, 0xFF),
        .select_bot  = C2D_Color32(0x78, 0x45, 0x05, 0xFF),
        .badge_bg    = C2D_Color32(0x52, 0x33, 0x08, 0xFF),
        .badge_fg    = C2D_Color32(0xFF, 0xD4, 0x70, 0xFF)
    };

    s_initialized = true;
}

const UiThemePalette* ui_theme_get(ThemeId id) {
    init_themes();
    if ((unsigned)id >= (unsigned)THEME_COUNT) {
        return &s_themes[THEME_BLUE];
    }
    return &s_themes[id];
}

ThemeId ui_theme_from_key(const char* key) {
    init_themes();
    if (key == NULL) {
        return THEME_BLUE;
    }
    for (int i = 0; i < (int)THEME_COUNT; i++) {
        if (strcmp(s_themes[i].key, key) == 0) {
            return s_themes[i].id;
        }
    }
    return THEME_BLUE;
}
