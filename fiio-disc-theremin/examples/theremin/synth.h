#ifndef THEREMIN_SYNTH_H
#define THEREMIN_SYNTH_H
#include <stdint.h>
#include <math.h>
#include <stdbool.h>

enum { RATE=48000, BLOCK=128, TABLE=2048 };
enum { CLASSIC, PURE, REED };
typedef struct {float phase,increment,gain;} Voice;
static float tone[3][TABLE+1];

// X spans two octaves. Fixed note locations let the finger travel
// vertically without altering the frequency, even on the circular screen.
static float midi_note(int x,int octave){
    if(x<60)x=60;
    if(x>300)x=300;
    return 69.f+12*octave+(x-180)*.1f;
}
static float hz(int x,int octave){return 440.f*exp2f((midi_note(x,octave)-69.f)/12.f);}
static float loudness(int y){
    if(y<74)y=74;
    if(y>268)y=268;
    float v=(268-y)/194.f;
    return v*v;
}
static void waves(void){
    for(int i=0;i<TABLE;i++){
        double a=i*2*M_PI/TABLE;
        tone[PURE][i]=sin(a);
        tone[CLASSIC][i]=.80*sin(a)+.14*sin(2*a)+.06*sin(3*a);
        tone[REED][i]=.68*sin(a)+.21*sin(3*a)+.08*sin(5*a)+.03*sin(7*a);
    }
    for(int v=0;v<3;v++)tone[v][TABLE]=tone[v][0];
}
// The UI publishes both axes and settings in a single atomic word.
static unsigned control(int x,int y,int octave,int sound,bool held){
    // Saturate out-of-display coordinates before packing the two axes.
    x=x<0?0:x>359?359:x;
    y=y<0?0:y>359?359:y;
    return x|(y<<9)|((octave+1)<<18)|(sound<<20)|(held<<22);
}
static void render(Voice *v,unsigned word,int32_t *samples){
    int x=word&511,y=(word>>9)&511,octave=(int)((word>>18)&3)-1;
    bool held=(word>>22)&1;
    const float *wave=tone[(word>>20)&3];
    float inc=hz(x,octave)*TABLE/RATE,amp=held?loudness(y):0;
    if(v->gain<.00001f)v->increment=inc;
    for(int i=0;i<BLOCK;i++){
        v->increment+=(inc-v->increment)*.004f;
        v->gain+=(amp-v->gain)*(held?.004f:.0028f);
        if(!held&&v->gain<.000001f)v->gain=0;
        int j=(int)v->phase;
        float value=wave[j]+(wave[j+1]-wave[j])*(v->phase-j);
        int32_t pcm=(int32_t)(value*v->gain*1073741824.f);
        samples[i*2]=samples[i*2+1]=pcm;
        v->phase+=v->increment;
        if(v->phase>=TABLE)v->phase-=TABLE;
    }
}
#endif
