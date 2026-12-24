#ifndef DISC_VISUAL_DATA_H
#define DISC_VISUAL_DATA_H
#include <stdint.h>
#include <stdbool.h>
enum { VIS_FFT = 4096 };
/* A chronological, stereo PCM snapshot. Analysis only; never sent to audio. */
typedef struct {
    int16_t left[VIS_FFT], right[VIS_FFT];
    unsigned count, rate, generation;
    uint64_t serial;
} VisSnapshot;
bool music_visual_snapshot(VisSnapshot *snapshot);
#endif
