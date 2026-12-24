#ifndef TOOLBOX_MIC_SESSION_H
#define TOOLBOX_MIC_SESSION_H
#include <sys/types.h>
#include "tuner.h"

enum MicState { MIC_OFF, MIC_CONNECTING, MIC_READY, MIC_LISTENING, MIC_ERROR };
typedef struct { pid_t pid; int fd; } MicChild;
typedef struct {
    enum MicState state;
    MicChild voice;
    char address[18],message[112],path[128];
    unsigned rate;
    uint32_t last_sample;
    TunerStream stream;
    TunerPitch pitch;
    unsigned revision,measurement;
} MicSession;

void mic_init(MicSession *s);
bool mic_begin(MicSession *s,const char *connected_address);
void mic_open_result(MicSession *s,const char *path,unsigned rate,const char *error,uint32_t now);
void mic_listen(MicSession *s,uint32_t now);
void mic_pause(MicSession *s);
void mic_close(MicSession *s);
void mic_error(MicSession *s,const char *message);
void mic_poll(MicSession *s,uint32_t now);
#endif
