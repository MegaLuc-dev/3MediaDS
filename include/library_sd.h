#ifndef LIBRARY_SD_H
#define LIBRARY_SD_H

#include <3ds.h>
#include <stdbool.h>
#include <stdint.h>

#define MAX_LIBRARY_TRACKS  256
#define MAX_NAVI_ALBUMS     50
#define MAX_NAVI_SONGS      128
#define DEFAULT_MUSIC_DIR   "sdmc:/Music"
#define ALT_MUSIC_DIR       "sdmc:/3ds/3MediaDS/music"

typedef enum {
    SRC_SD = 0,
    SRC_NAVIDROME
} MediaSource;

typedef enum {
    AUDIO_FMT_UNKNOWN = 0,
    AUDIO_FMT_FLAC,
    AUDIO_FMT_MP3,
    AUDIO_FMT_WAV,
    AUDIO_FMT_OGG
} AudioFormat;

typedef struct {
    char        path[320];
    char        navidrome_id[64];
    char        cover_art_id[64];
    char        title[96];
    char        artist[64];
    char        album[64];
    char        quality_badge[48];
    AudioFormat format;
    u32         sample_rate;
    u16         bits_per_sample;
    u16         bitrate_kbps;
    float       duration_sec;
    MediaSource source;
    bool        starred;
    u32         cover_color_a;
    u32         cover_color_b;
    u32         cover_accent;
} TrackInfo;

int library_sd_scan(const char* music_dir, TrackInfo* out_tracks, int max_tracks);
AudioFormat library_detect_format(const char* path);
const char* audio_format_name(AudioFormat fmt);

#endif /* LIBRARY_SD_H */
