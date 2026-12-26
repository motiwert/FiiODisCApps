#ifndef DISC_EXPORT_HQ_H
#define DISC_EXPORT_HQ_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* read callback: decoded stereo S32 frames, zero at EOF, negative on failure. */
typedef int (*hq_reader)(void *context,int32_t *pcm,unsigned capacity);
typedef int (*hq_cancel)(void *context);
typedef void (*hq_progress)(void *context,int stage,unsigned value);
enum {HQ_OK,HQ_CANCELLED,HQ_EXISTS,HQ_IO,HQ_DECODE,HQ_RATE,HQ_ENCODER,HQ_MEMORY,HQ_INVALID,HQ_ENGINE};
enum {HQ_RENDER=1,HQ_ENCODE=2};
/* Pitch parameters are total cents (100 cents = one semitone). */
int hq_export_path(const char *source,int pitch,int tempo,char *dest,size_t capacity);
int hq_export_mp3(const char *source,int rate,int pitch,int tempo,hq_reader read,hq_cancel cancel,hq_progress progress,void *context);
#ifdef __cplusplus
}
#endif
#endif
