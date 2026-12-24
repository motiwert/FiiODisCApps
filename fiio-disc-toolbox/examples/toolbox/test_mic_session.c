#include "mic_session.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

static uint32_t now(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);
}
static void await(MicSession *s,enum MicState want){
    for(int i=0;i<500&&s->state!=want&&s->state!=MIC_ERROR;++i){mic_poll(s,now());usleep(5000);}
    if(s->state!=want)fprintf(stderr,"wanted %d got %d: %s\n",want,s->state,s->message);
    assert(s->state==want);
}
int main(void){
    MicSession s;mic_init(&s);
    /* Invalid and fragmented protocol messages are never accepted. */
    s.state=MIC_SCANNING;
    const char *first="DEVICE\t12:34:56:78:90:AB\tpaired\tStu";
    mic_feed(&s,first,strlen(first),now());
    const char *rest="dio Buds\nDEVICE\tbad\tnew\tOther\nLIST\t\n";
    mic_feed(&s,rest,strlen(rest),now());
    assert(s.state==MIC_DEVICES&&s.total==1&&!strcmp(s.devices[0].name,"Studio Buds"));
    s.selected=s.devices[0];s.state=MIC_CONNECTING;
    const char *bad="MIC\t/org/bluealsa/hci0/dev_12_34_56_78_90_AB/a2dpsnk/source\t8000\n";
    mic_feed(&s,bad,strlen(bad),now());assert(s.state==MIC_ERROR);
    s.state=MIC_CONNECTING;
    bad="MIC\t/org/bluealsa/hci0/dev_12_34_56_78_90_AB/hfpag/source\t44100\n";
    mic_feed(&s,bad,strlen(bad),now());assert(s.state==MIC_ERROR);
    mic_close(&s);
    /* Simulated helper and microphone use the same real child/pipe path. */
    mic_scan(&s,now());await(&s,MIC_DEVICES);assert(s.total==2);
    mic_choose(&s,0,now());await(&s,MIC_LISTENING);assert(s.rate==8000);
    for(int i=0;i<500&&!s.pitch.hz;++i){mic_poll(&s,now());usleep(5000);}
    assert(fabs(s.pitch.hz-440)<1.5);
    mic_pause(&s);assert(s.state==MIC_READY&&!s.voice.pid&&!s.pitch.hz);
    mic_listen(&s,now());await(&s,MIC_LISTENING);
    for(int i=0;i<500&&!s.pitch.hz;++i){mic_poll(&s,now());usleep(5000);}
    assert(fabs(s.pitch.hz-440)<1.5);
    /* Drain queued audio then advance the timestamp to prove a stalled
       capture cannot leave a frozen good pitch on screen. */
    for(int i=0;i<200;++i){mic_poll(&s,now());usleep(5000);}
    mic_poll(&s,now()+13001);assert(s.state==MIC_ERROR&&!s.voice.pid&&!s.radio.pid&&!s.pitch.hz);
    mic_close(&s);assert(s.state==MIC_OFF);
    puts("Mic session: fragmented protocol, profile/rate validation, scan/connect, live PCM, pause/resume, timeout and cleanup passed");
    return 0;
}
