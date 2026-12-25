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

typedef enum { PCM_VOICE=0, PCM_S16, PCM_S24_PACKED, PCM_S24_PADDED, PCM_S32 } capture_format;

typedef struct {
    int dir, fd;
    capture_format format;
    unsigned rate, sample_bytes, input_bytes;
    unsigned native_pending;
    unsigned char native_carry[8];
    uint32_t bytes, checked, synced, received;
    uint16_t peak, maximum;
    bool odd, sealed, failed;
    unsigned char carry;
    char name[48];
    int16_t history[2*HALF];
    unsigned pending;
    struct stat saved;
} recording;

/* Format describes decoded interleaved stereo little-endian PCM. */
int record_prepare(recording *r, const char *card);
int record_prepare_native(recording *r,const char *card,unsigned rate,capture_format format);
static inline bool record_native(const recording *r){return r->format!=PCM_VOICE;}
static inline unsigned record_frame_bytes(const recording *r){return r->sample_bytes?r->sample_bytes*2:4;}
static inline unsigned record_rate(const recording *r){return r->rate?r->rate:RATE;}
static inline unsigned record_byte_rate(const recording *r){return record_frame_bytes(r)*record_rate(r);}
static inline unsigned record_seconds(const recording *r){return r->bytes/record_byte_rate(r);}
static inline unsigned record_input_rate(const recording *r){return record_native(r)?record_rate(r):MIC_RATE;}
static inline unsigned record_bits(const recording *r){return record_frame_bytes(r)*4;}
int record_copy_target(recording *r, int dir, const char *name, uint32_t original_bytes);
int record_append(recording *r, const unsigned char *pcm, size_t count);
int record_seal(recording *r);
int record_finish(recording *r);
void record_release(recording *r);
void record_abort(recording *r);
int record_check(const recording *r);
int record_delete(recording *r);
#endif
