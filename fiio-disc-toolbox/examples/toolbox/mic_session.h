#ifndef TOOLBOX_MIC_SESSION_H
#define TOOLBOX_MIC_SESSION_H
#include <sys/types.h>
#include "tuner.h"

enum MicState { MIC_OFF, MIC_SCANNING, MIC_DEVICES, MIC_CONNECTING, MIC_READY, MIC_LISTENING, MIC_ERROR };
typedef struct { char addr[18],name[112]; bool known; } MicDevice;
typedef struct { pid_t pid; int fd; } MicChild;
typedef struct {
    enum MicState state;
    MicChild radio,voice;
    MicDevice devices[32],selected;
    unsigned total,rate;
    char message[112],path[128],line[512];
    unsigned used;
    bool overflow;
    uint32_t operation_at,last_sample;
    TunerStream stream;
    TunerPitch pitch;
    unsigned revision,measurement;
} MicSession;

void mic_init(MicSession *s);
void mic_scan(MicSession *s,uint32_t now);
void mic_choose(MicSession *s,unsigned index,uint32_t now);
void mic_listen(MicSession *s,uint32_t now);
void mic_pause(MicSession *s);
void mic_close(MicSession *s);
void mic_poll(MicSession *s,uint32_t now);
/* Protocol feed is separated from transport for fragmented-line tests. */
void mic_feed(MicSession *s,const char *data,size_t n,uint32_t now);
#endif
