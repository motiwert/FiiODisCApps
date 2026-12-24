#ifndef DISC_VISUAL_CAPTURE_H
#define DISC_VISUAL_CAPTURE_H
#include "visual_data.h"
#include <pthread.h>
#include <string.h>

/* One decoder producer, one UI consumer. The realtime producer never waits
 * for the renderer; the next successful block restarts after a missed block.
 * Higher rates are averaged down for display only, not for the audio output. */
static pthread_mutex_t visual_lock=PTHREAD_MUTEX_INITIALIZER;
static int16_t captured_l[VIS_FFT],captured_r[VIS_FFT];
static unsigned capture_pos,capture_count,capture_rate,capture_factor=1,capture_pending,capture_generation;
static uint64_t capture_serial;
static int64_t capture_sum_l,capture_sum_r;
static bool capture_gap;

static void capture_reset_locked(void){
    capture_pos=capture_count=capture_pending=0;
    capture_sum_l=capture_sum_r=0;capture_gap=false;++capture_generation;
}
static void capture_begin(unsigned rate){
    pthread_mutex_lock(&visual_lock);
    capture_factor=rate>48000?(rate-1)/48000+1:1;
    capture_rate=rate?(rate+capture_factor/2)/capture_factor:0;
    capture_reset_locked();
    pthread_mutex_unlock(&visual_lock);
}
static void capture_feed(const int32_t *pcm,unsigned frames){
    if(pthread_mutex_trylock(&visual_lock)!=0){capture_gap=true;return;}
    if(capture_gap){capture_pos=capture_count=capture_pending=0;capture_sum_l=capture_sum_r=0;capture_gap=false;}
    if(capture_rate){
        for(unsigned i=0;i<frames;++i){
            capture_sum_l+=pcm[2*i]>>16;capture_sum_r+=pcm[2*i+1]>>16;
            if(++capture_pending==capture_factor){
                captured_l[capture_pos]=(int16_t)(capture_factor==1?capture_sum_l:capture_sum_l/(int64_t)capture_factor);
                captured_r[capture_pos]=(int16_t)(capture_factor==1?capture_sum_r:capture_sum_r/(int64_t)capture_factor);
                capture_pos=(capture_pos+1)&(VIS_FFT-1);
                if(capture_count<VIS_FFT)++capture_count;
                ++capture_serial;capture_pending=0;capture_sum_l=capture_sum_r=0;
            }
        }
    }
    pthread_mutex_unlock(&visual_lock);
}
bool music_visual_snapshot(VisSnapshot *s){
    if(pthread_mutex_trylock(&visual_lock)!=0)return false;
    s->count=capture_count;s->rate=capture_rate;s->generation=capture_generation;s->serial=capture_serial;
    unsigned start=(capture_pos+VIS_FFT-capture_count)&(VIS_FFT-1);
    unsigned first=VIS_FFT-start;
    if(first>capture_count)first=capture_count;
    memcpy(s->left,captured_l+start,first*sizeof(int16_t));
    memcpy(s->right,captured_r+start,first*sizeof(int16_t));
    memcpy(s->left+first,captured_l,(capture_count-first)*sizeof(int16_t));
    memcpy(s->right+first,captured_r,(capture_count-first)*sizeof(int16_t));
    pthread_mutex_unlock(&visual_lock);
    return true;
}
#endif
