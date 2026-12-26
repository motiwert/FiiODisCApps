#ifndef WOODEN_FISH_MUSIC_H
#define WOODEN_FISH_MUSIC_H

#include "disc_hw.h"
#include <stdbool.h>
#include "visual_data.h"

typedef enum {
    MUSIC_STOPPED,
    MUSIC_OPENING,
    MUSIC_PLAYING,
    MUSIC_FINISHED,
    MUSIC_DECODER_UNAVAILABLE,
    MUSIC_DECODE_ERROR,
    MUSIC_OUTPUT_ERROR,
    MUSIC_PAUSED,
} music_status;

unsigned music_energy(void);
int music_play(disc_hw_audio *audio, const char *path);
void music_stop(void);
void music_pause(bool pause);
bool music_at_beginning(void);
void music_set_attenuation(unsigned int value);
music_status music_get_status(void);

#endif
