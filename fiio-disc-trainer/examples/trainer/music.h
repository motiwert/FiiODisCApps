#ifndef WOODEN_FISH_MUSIC_H
#define WOODEN_FISH_MUSIC_H

#include "disc_hw.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    MUSIC_STOPPED,
    MUSIC_OPENING,
    MUSIC_PLAYING,
    MUSIC_FINISHED,
    MUSIC_DECODER_UNAVAILABLE,
    MUSIC_DECODE_ERROR,
    MUSIC_OUTPUT_ERROR,
    MUSIC_EXPORTING,
    MUSIC_EXPORTED,
    MUSIC_EXPORT_FAILED,
    MUSIC_EXPORT_CANCELLED,
    MUSIC_PAUSED,
} music_status;

void set_speed(int percent);
void set_pitch(int n);
void set_fine_pitch(int cents);
int music_play(disc_hw_audio *audio, const char *path);
void music_stop(void);
void music_pause(bool pause);
bool music_at_beginning(void);
/* Source-file timeline, unaffected by pitch/tempo. Zero duration means unknown. */
unsigned music_position_ms(void);
unsigned music_duration_ms(void);
bool music_seek_available(void);
bool music_seek_ms(unsigned position);
bool music_seek_failed(void);
void music_set_attenuation(unsigned int value);
music_status music_get_status(void);
/* 0..11 major, 12..23 minor, -1 unknown. */
int music_get_key(void);
void music_clear_key(void);
int music_export(const char *path,int pitch,int tempo);
void music_cancel_export(void);
void music_export_progress(int *stage,unsigned *value);
int music_export_result(void);

#endif
