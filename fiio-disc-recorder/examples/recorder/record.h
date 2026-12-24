#ifndef RECORDER_H
#define RECORDER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>

#define MIC_RATE 8000
#define UPSAMPLE 6
#define RATE (MIC_RATE * UPSAMPLE)
#define BYTES_SEC (RATE * 4)
#define GROUP (4 * UPSAMPLE)
#define MAX_AUDIO (0xffff0000u - 0xffff0000u % GROUP)
#define RESERVE (1024u * 1024u)
#define SAVE_DIR "Recordings"
#define HALF 16

typedef struct {
    int dir, fd;
    uint32_t bytes, checked, synced, received;
    uint16_t peak, maximum;
    bool odd, sealed, failed;
    unsigned char carry;
    char name[48];
    int16_t history[2*HALF];
    unsigned pending;
    struct stat saved;
} recording;

int record_prepare(recording *r, const char *card);
int record_copy_target(recording *r, int dir, const char *name, uint32_t original_bytes);
int record_append(recording *r, const unsigned char *pcm, size_t count);
int record_seal(recording *r);
int record_finish(recording *r);
void record_release(recording *r);
void record_abort(recording *r);
int record_check(const recording *r);
int record_delete(recording *r);
#endif
