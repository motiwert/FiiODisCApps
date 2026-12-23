#ifndef RECORDER_H
#define RECORDER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define RATE 8000
#define BYTES_SEC (RATE * 2)
#define MAX_AUDIO (0xffff0000u)
#define RESERVE (1024u * 1024u)
#define SAVE_DIR "Recordings"

typedef struct {
    int dir, fd;
    uint32_t bytes, checked, synced;
    uint16_t peak, maximum;
    bool odd;
    unsigned char carry;
    char name[48];
} recording;

int record_prepare(recording *r, const char *card);
int record_append(recording *r, const unsigned char *pcm, size_t count);
int record_finish(recording *r);
#endif
