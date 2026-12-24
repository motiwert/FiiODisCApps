#include "mic_session.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

static uint32_t now(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);
}
static void pitch(MicSession *s){
    for(int i=0;i<500&&!s->pitch.hz&&s->state==MIC_LISTENING;++i){mic_poll(s,now());usleep(5000);}
    assert(s->state==MIC_LISTENING&&fabs(s->pitch.hz-440)<1.5);
}
int main(void){
    MicSession s;mic_init(&s);
    const char *addr="12:34:56:78:90:AB";
    const char *path="/org/bluealsa/hci0/dev_12_34_56_78_90_AB/hfpag/source";
    assert(!mic_begin(&s,NULL)&&s.state==MIC_ERROR&&!s.voice.pid);
    assert(mic_begin(&s,addr));
    mic_open_result(&s,"/org/bluealsa/hci0/dev_00_11_22_33_44_55/hfpag/source",8000,NULL,now());
    assert(s.state==MIC_ERROR&&!s.voice.pid);
    assert(mic_begin(&s,addr));
    mic_open_result(&s,"/org/bluealsa/hci0/dev_12_34_56_78_90_AB/a2dpsnk/source",8000,NULL,now());
    assert(s.state==MIC_ERROR&&!s.voice.pid);
    assert(mic_begin(&s,addr));mic_open_result(&s,path,44100,NULL,now());
    assert(s.state==MIC_ERROR&&!s.voice.pid);
    assert(mic_begin(&s,addr));mic_close(&s);mic_open_result(&s,path,8000,NULL,now());
    assert(s.state==MIC_OFF&&!s.voice.pid);
    assert(mic_begin(&s,addr));mic_open_result(&s,NULL,0,"Bluetooth not connected",now());
    assert(s.state==MIC_ERROR&&!s.voice.pid);
    assert(mic_begin(&s,addr));mic_open_result(&s,path,8000,NULL,now());
    assert(s.state==MIC_LISTENING&&s.rate==8000);pitch(&s);
    mic_pause(&s);assert(s.state==MIC_READY&&!s.voice.pid&&!s.pitch.hz);
    assert(mic_begin(&s,addr));mic_open_result(&s,path,8000,NULL,now());pitch(&s);
    for(int i=0;i<200;++i){mic_poll(&s,now());usleep(5000);}
    mic_poll(&s,now()+13001);assert(s.state==MIC_ERROR&&!s.voice.pid&&!s.pitch.hz);
    mic_close(&s);assert(s.state==MIC_OFF);
    puts("Mic session: connected link, profile/address/rate validation, stale response, live PCM, pause/resume, timeout and cleanup passed");
    return 0;
}
