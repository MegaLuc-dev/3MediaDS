#ifndef NAVIDROME_H
#define NAVIDROME_H

#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "library_sd.h"

struct AppState;

typedef struct {
    char id[64];
    char title[96];
    char artist[64];
    char cover_art_id[64];
    int  song_count;
    int  year;
} NavidromeAlbum;

typedef enum {
    NAVI_VIEW_ALBUMS = 0,
    NAVI_VIEW_SONGS
} NavidromeSubview;

bool navidrome_init(void);
void navidrome_shutdown(void);

bool navidrome_is_configured(const AppConfig* cfg);
void navidrome_build_stream_url(const NavidromeConfig* cfg,
                                const char* track_id,
                                char* out_url,
                                size_t out_size,
                                AudioFormat* out_fmt_hint);

void navidrome_request_albums(const AppConfig* cfg);
void navidrome_request_album_songs(const AppConfig* cfg,
                                   const char* album_id,
                                   const char* album_name);
void navidrome_request_star(const AppConfig* cfg, const char* track_id, bool star);
void navidrome_request_cover(const AppConfig* cfg, const char* cover_id);
void navidrome_cancel_all(void);

/* Debe llamarse en el hilo principal (sube carátulas a VRAM y actualiza UI) */
void navidrome_poll_ui(struct AppState* app);

#endif /* NAVIDROME_H */
