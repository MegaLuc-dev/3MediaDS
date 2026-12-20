#ifndef UI_THEME_H
#define UI_THEME_H

#include <citro2d.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* ============================================================================
 * Sistema de 8 temas de color estilo reproductores MP3/MP4 de los años 2000
 * sobre chasis metálico grafito oscuro de alto contraste.
 *
 * Nota: en futuras fases los fondos e iconos pueden sustituirse cargando un
 * C2D_SpriteSheet desde gfx/ sin cambiar la lógica de las vistas.
 * ============================================================================ */

typedef enum {
    THEME_BLUE = 0,
    THEME_GREEN,
    THEME_RED,
    THEME_ORANGE,
    THEME_PURPLE,
    THEME_PINK,
    THEME_CYAN,
    THEME_AMBER,
    THEME_COUNT
} ThemeId;

typedef struct {
    ThemeId     id;
    const char* key;
    const char* name;
    u32         accent;
    u32         accent_hi;
    u32         accent_dark;
    u32         accent_soft;
    u32         eq_top;
    u32         eq_bottom;
    u32         select_top;
    u32         select_bot;
    u32         badge_bg;
    u32         badge_fg;
} UiThemePalette;

const UiThemePalette* ui_theme_get(ThemeId id);
ThemeId ui_theme_from_key(const char* key);

/* Paleta neutra de chasis, paneles, texto y colores semánticos */
#define UI_COL_BG_TOP         C2D_Color32(0x14, 0x18, 0x20, 0xFF)
#define UI_COL_BG_TOP_BOT     C2D_Color32(0x0B, 0x0E, 0x14, 0xFF)
#define UI_COL_BG_BOT         C2D_Color32(0x18, 0x1D, 0x27, 0xFF)
#define UI_COL_BG_BOT_END     C2D_Color32(0x0D, 0x10, 0x17, 0xFF)

#define UI_COL_PANEL_TOP      C2D_Color32(0x2D, 0x35, 0x45, 0xFF)
#define UI_COL_PANEL_BOT      C2D_Color32(0x1C, 0x22, 0x2E, 0xFF)
#define UI_COL_PANEL_INSET    C2D_Color32(0x0B, 0x0F, 0x18, 0xFF)
#define UI_COL_PANEL_INSET_HI C2D_Color32(0x13, 0x1A, 0x28, 0xFF)

#define UI_COL_BEVEL_LIGHT    C2D_Color32(0x6E, 0x80, 0x9C, 0xA8)
#define UI_COL_BEVEL_SUBTLE   C2D_Color32(0x52, 0x61, 0x7A, 0x80)
#define UI_COL_BEVEL_SHADOW   C2D_Color32(0x06, 0x08, 0x0D, 0xDC)

#define UI_COL_CHROME_HI      C2D_Color32(0x8E, 0x9B, 0xB0, 0xFF)
#define UI_COL_CHROME_MID     C2D_Color32(0x46, 0x50, 0x63, 0xFF)
#define UI_COL_CHROME_DARK    C2D_Color32(0x1F, 0x25, 0x30, 0xFF)

#define UI_COL_GLOSS_TOP      C2D_Color32(0xFF, 0xFF, 0xFF, 0x48)
#define UI_COL_GLOSS_BOT      C2D_Color32(0xFF, 0xFF, 0xFF, 0x08)

#define UI_COL_TEXT           C2D_Color32(0xF1, 0xF5, 0xFA, 0xFF)
#define UI_COL_TEXT_DIM       C2D_Color32(0x96, 0xA6, 0xBC, 0xFF)
#define UI_COL_TEXT_DARK      C2D_Color32(0x08, 0x10, 0x1B, 0xFF)

#define UI_COL_OK             C2D_Color32(0x3E, 0xE2, 0x8B, 0xFF)
#define UI_COL_WARN           C2D_Color32(0xFF, 0xC1, 0x38, 0xFF)
#define UI_COL_WARN_DARK      C2D_Color32(0x7A, 0x4E, 0x0A, 0xFF)
#define UI_COL_ERR            C2D_Color32(0xFF, 0x5A, 0x6E, 0xFF)

/* Métricas de diseño compartidas (coherentes entre renderizado y tacto) */
#define UI_STATUSBAR_H        22.0f
#define UI_TABBAR_H           28.0f
#define UI_FOOTER_H           34.0f
#define UI_FOOTER_Y           (240.0f - UI_FOOTER_H)

/* Rueda metálica del panel de reproductor (pantalla inferior 320x240) */
#define UI_WHEEL_CX           94.0f
#define UI_WHEEL_CY           117.0f
#define UI_WHEEL_OUTER_R      72.0f
#define UI_WHEEL_INNER_R      30.0f

/* Geometría de botones laterales en modo reproductor (36..200) */
#define UI_SIDE_BTN_X         186.0f
#define UI_SIDE_BTN_W         122.0f
#define UI_SIDE_BTN_H         28.0f
#define UI_SIDE_BTN_GAP       6.0f
#define UI_SIDE_BTN_Y0        36.0f

/* Selector de 8 temas de color en Ajustes (pantalla inferior) */
#define UI_THEME_SWATCH_X0    10.0f
#define UI_THEME_SWATCH_Y     43.0f
#define UI_THEME_SWATCH_W     33.0f
#define UI_THEME_SWATCH_H     24.0f
#define UI_THEME_SWATCH_GAP   5.0f

/* Tabla de ajustes (remapeo L/R/ZL/ZR en pantalla inferior, 86..202) */
#define UI_SET_TRIG_X         10.0f
#define UI_SET_TRIG_W         46.0f
#define UI_SET_X_SHORT        62.0f
#define UI_SET_X_LONG         188.0f
#define UI_SET_COL_W          122.0f
#define UI_SET_Y0             86.0f
#define UI_SET_ROW_H          26.0f
#define UI_SET_ROW_GAP        4.0f

/* ============================================================================
 * Helpers de primitivas citro2d
 * ============================================================================ */

static inline void ui_draw_bevel_panel(float x, float y, float w, float h, float z,
                                       u32 top_col, u32 bot_col) {
    C2D_DrawRectangle(x, y, z, w, h, top_col, top_col, bot_col, bot_col);
    /* Borde superior claro + izquierdo suave */
    C2D_DrawRectSolid(x, y, z + 0.01f, w, 1.0f, UI_COL_BEVEL_LIGHT);
    C2D_DrawRectSolid(x, y, z + 0.01f, 1.0f, h, UI_COL_BEVEL_SUBTLE);
    /* Sombra inferior + derecha de 1 px */
    C2D_DrawRectSolid(x, y + h - 1.0f, z + 0.01f, w, 1.0f, UI_COL_BEVEL_SHADOW);
    C2D_DrawRectSolid(x + w - 1.0f, y, z + 0.01f, 1.0f, h, UI_COL_BEVEL_SHADOW);
}

static inline void ui_draw_inset_panel(float x, float y, float w, float h, float z) {
    C2D_DrawRectangle(x, y, z, w, h,
                      UI_COL_PANEL_INSET, UI_COL_PANEL_INSET,
                      UI_COL_PANEL_INSET_HI, UI_COL_PANEL_INSET_HI);
    C2D_DrawRectSolid(x, y, z + 0.01f, w, 1.0f, UI_COL_BEVEL_SHADOW);
    C2D_DrawRectSolid(x, y, z + 0.01f, 1.0f, h, UI_COL_BEVEL_SHADOW);
    C2D_DrawRectSolid(x, y + h - 1.0f, z + 0.01f, w, 1.0f, UI_COL_BEVEL_SUBTLE);
    C2D_DrawRectSolid(x + w - 1.0f, y, z + 0.01f, 1.0f, h, UI_COL_BEVEL_SUBTLE);
}

static inline void ui_draw_glossy_bar(float x, float y, float w, float h, float z,
                                      u32 top_col, u32 bot_col) {
    C2D_DrawRectangle(x, y, z, w, h, top_col, top_col, bot_col, bot_col);
    /* Brillo superior estilo Frutiger Aero */
    float gloss_h = h * 0.48f;
    if (gloss_h > 1.0f) {
        C2D_DrawRectangle(x + 1.0f, y + 1.0f, z + 0.01f,
                          w - 2.0f, gloss_h,
                          UI_COL_GLOSS_TOP, UI_COL_GLOSS_TOP,
                          UI_COL_GLOSS_BOT, UI_COL_GLOSS_BOT);
    }
    C2D_DrawRectSolid(x, y, z + 0.02f, w, 1.0f, UI_COL_BEVEL_LIGHT);
    C2D_DrawRectSolid(x, y + h - 1.0f, z + 0.02f, w, 1.0f, UI_COL_BEVEL_SHADOW);
}

static inline void ui_draw_bevel_button(float x, float y, float w, float h, float z,
                                        bool active, bool pressed,
                                        u32 accent_top, u32 accent_bot) {
    u32 top_c = active ? accent_top : C2D_Color32(0x38, 0x42, 0x56, 0xFF);
    u32 bot_c = active ? accent_bot : C2D_Color32(0x1E, 0x24, 0x31, 0xFF);
    if (pressed) {
        u32 tmp = top_c;
        top_c = bot_c;
        bot_c = tmp;
    }

    C2D_DrawRectangle(x, y, z, w, h, top_c, top_c, bot_c, bot_c);
    if (!pressed) {
        C2D_DrawRectangle(x + 1.0f, y + 1.0f, z + 0.01f,
                          w - 2.0f, h * 0.45f,
                          UI_COL_GLOSS_TOP, UI_COL_GLOSS_TOP,
                          UI_COL_GLOSS_BOT, UI_COL_GLOSS_BOT);
    }
    u32 hi = pressed ? UI_COL_BEVEL_SHADOW : UI_COL_BEVEL_LIGHT;
    u32 sh = pressed ? UI_COL_BEVEL_LIGHT : UI_COL_BEVEL_SHADOW;
    C2D_DrawRectSolid(x, y, z + 0.02f, w, 1.0f, hi);
    C2D_DrawRectSolid(x, y, z + 0.02f, 1.0f, h, hi);
    C2D_DrawRectSolid(x, y + h - 1.0f, z + 0.02f, w, 1.0f, sh);
    C2D_DrawRectSolid(x + w - 1.0f, y, z + 0.02f, 1.0f, h, sh);
}

static inline void ui_draw_text(C2D_TextBuf buf, const char* str, float x, float y,
                                float z, float scale, u32 color, u32 flags) {
    C2D_Text txt;
    C2D_TextParse(&txt, buf, str);
    C2D_TextOptimize(&txt);
    C2D_DrawText(&txt, flags | C2D_WithColor, x, y, z, scale, scale, color);
}

static inline float ui_measure_text_width(C2D_TextBuf buf, const char* str, float scale) {
    C2D_Text txt;
    float w = 0.0f;
    float h = 0.0f;
    C2D_TextParse(&txt, buf, str);
    C2D_TextGetDimensions(&txt, scale, scale, &w, &h);
    return w;
}

/* ============================================================================
 * Iconos vectoriales nítidos (sin depender de glifos Unicode ni sprites)
 * ============================================================================ */

static inline void ui_draw_icon_play(float cx, float cy, float size, float z, u32 col) {
    C2D_DrawTriangle(cx - size * 0.42f, cy - size * 0.55f, col,
                     cx - size * 0.42f, cy + size * 0.55f, col,
                     cx + size * 0.58f, cy, col, z);
}

static inline void ui_draw_icon_pause(float cx, float cy, float size, float z, u32 col) {
    float bar_w = size * 0.28f;
    float bar_h = size * 0.96f;
    float gap = size * 0.24f;
    C2D_DrawRectSolid(cx - gap * 0.5f - bar_w, cy - bar_h * 0.5f, z, bar_w, bar_h, col);
    C2D_DrawRectSolid(cx + gap * 0.5f, cy - bar_h * 0.5f, z, bar_w, bar_h, col);
}

static inline void ui_draw_icon_prev(float cx, float cy, float size, float z, u32 col) {
    float bar_w = size * 0.18f;
    float h = size * 0.52f;
    C2D_DrawRectSolid(cx - size * 0.55f, cy - h, z, bar_w, h * 2.0f, col);
    C2D_DrawTriangle(cx + size * 0.08f, cy - h, col,
                     cx + size * 0.08f, cy + h, col,
                     cx - size * 0.36f, cy, col, z);
    C2D_DrawTriangle(cx + size * 0.58f, cy - h, col,
                     cx + size * 0.58f, cy + h, col,
                     cx + size * 0.12f, cy, col, z);
}

static inline void ui_draw_icon_next(float cx, float cy, float size, float z, u32 col) {
    float bar_w = size * 0.18f;
    float h = size * 0.52f;
    C2D_DrawTriangle(cx - size * 0.58f, cy - h, col,
                     cx - size * 0.58f, cy + h, col,
                     cx - size * 0.12f, cy, col, z);
    C2D_DrawTriangle(cx - size * 0.08f, cy - h, col,
                     cx - size * 0.08f, cy + h, col,
                     cx + size * 0.36f, cy, col, z);
    C2D_DrawRectSolid(cx + size * 0.37f, cy - h, z, bar_w, h * 2.0f, col);
}

static inline void ui_draw_icon_lock(float cx, float cy, float s, float z, u32 col) {
    /* Arco del candado */
    C2D_DrawRectSolid(cx - s * 0.30f, cy - s * 0.62f, z, s * 0.60f, s * 0.14f, col);
    C2D_DrawRectSolid(cx - s * 0.30f, cy - s * 0.62f, z, s * 0.14f, s * 0.50f, col);
    C2D_DrawRectSolid(cx + s * 0.16f, cy - s * 0.62f, z, s * 0.14f, s * 0.50f, col);
    /* Cuerpo del candado */
    C2D_DrawRectSolid(cx - s * 0.46f, cy - s * 0.16f, z, s * 0.92f, s * 0.72f, col);
    /* Ojo de cerradura */
    C2D_DrawCircleSolid(cx, cy + s * 0.18f, z + 0.01f, s * 0.14f, UI_COL_PANEL_INSET);
}

static inline void ui_draw_icon_star(float cx, float cy, float r_outer, float z,
                                     u32 col, bool filled) {
    float r_inner = r_outer * 0.44f;
    const float pi = 3.14159265f;
    if (filled) {
        for (int i = 0; i < 5; i++) {
            float a0 = -pi * 0.5f + (float)i * (2.0f * pi / 5.0f);
            float a1 = a0 + (pi / 5.0f);
            float x0 = cx + cosf(a0) * r_outer;
            float y0 = cy + sinf(a0) * r_outer;
            float x1 = cx + cosf(a1) * r_inner;
            float y1 = cy + sinf(a1) * r_inner;
            float x_prev = cx + cosf(a0 - pi / 5.0f) * r_inner;
            float y_prev = cy + sinf(a0 - pi / 5.0f) * r_inner;
            C2D_DrawTriangle(cx, cy, col, x0, y0, col, x1, y1, col, z);
            C2D_DrawTriangle(cx, cy, col, x_prev, y_prev, col, x0, y0, col, z);
        }
    } else {
        for (int i = 0; i < 5; i++) {
            float a0 = -pi * 0.5f + (float)i * (2.0f * pi / 5.0f);
            float a1 = a0 + (pi / 5.0f);
            float a2 = a0 + (2.0f * pi / 5.0f);
            float x0 = cx + cosf(a0) * r_outer;
            float y0 = cy + sinf(a0) * r_outer;
            float x1 = cx + cosf(a1) * r_inner;
            float y1 = cy + sinf(a1) * r_inner;
            float x2 = cx + cosf(a2) * r_outer;
            float y2 = cy + sinf(a2) * r_outer;
            C2D_DrawLine(x0, y0, col, x1, y1, col, 1.3f, z);
            C2D_DrawLine(x1, y1, col, x2, y2, col, 1.3f, z);
        }
    }
}

static inline void ui_draw_icon_wifi(float x, float y, float z, u8 strength,
                                     bool connected, u32 active_col) {
    for (int i = 0; i < 3; i++) {
        float bw = 3.0f;
        float bh = 4.0f + (float)i * 3.0f;
        float bx = x + (float)i * 4.5f;
        float by = y + (10.0f - bh);
        u32 col = (connected && strength > i)
                      ? active_col
                      : C2D_Color32(0x45, 0x52, 0x66, 0xFF);
        C2D_DrawRectSolid(bx, by, z, bw, bh, col);
    }
}

static inline void ui_draw_icon_battery(float x, float y, float z, u8 level, bool charging) {
    float bw = 20.0f;
    float bh = 10.0f;
    u32 border = UI_COL_BEVEL_LIGHT;
    C2D_DrawRectSolid(x, y, z, bw, 1.0f, border);
    C2D_DrawRectSolid(x, y + bh - 1.0f, z, bw, 1.0f, border);
    C2D_DrawRectSolid(x, y, z, 1.0f, bh, border);
    C2D_DrawRectSolid(x + bw - 1.0f, y, z, 1.0f, bh, border);
    C2D_DrawRectSolid(x + bw, y + 3.0f, z, 2.0f, 4.0f, border);

    u32 fill_col = charging ? UI_COL_WARN : (level <= 1 ? UI_COL_ERR : UI_COL_OK);
    for (int i = 0; i < 5; i++) {
        if (i < (int)level) {
            C2D_DrawRectSolid(x + 2.0f + (float)i * 3.3f, y + 2.0f, z + 0.01f,
                              2.5f, bh - 4.0f, fill_col);
        }
    }
}

#endif /* UI_THEME_H */
