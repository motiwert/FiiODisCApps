#ifndef SYSTEM_CAPTURE_H
#define SYSTEM_CAPTURE_H
#include "diagnostics.h"
#include <stdatomic.h>
#include <pthread.h>
typedef struct {
    CaptureDevice device;
    const char *card;
    bool record,bluetooth,receiver;
    char pcm_path[128];
    unsigned bt_rate,bt_channels,bt_bits,bt_sample_bytes;
    char bt_format[16],bt_codec[24];
    atomic_bool cancel,done;
    atomic_uint rate,channels,bits,frames,peak_l,peak_r,max_l,max_r,max_peak,overruns;
    char status[160],filename[64];
} Capture;
void capture_init(Capture *c,CaptureDevice device,const char *card,bool recording);
void capture_init_bt(Capture *c,const char *path,unsigned rate,const char *card,bool record);
void capture_init_rx(Capture *c,const char *path,unsigned rate,const char *format,const char *codec,const char *card,bool record);
void *capture_run_bt(void *arg);
void *capture_run(void *arg);
int wav_header(FILE *f,unsigned rate,unsigned channels,unsigned bits,uint32_t bytes);
void measure_frames(Capture *c,const void *buffer,unsigned frames,unsigned channels,unsigned bits);
#endif
