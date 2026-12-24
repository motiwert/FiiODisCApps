#ifndef TOOLBOX_REFERENCE_H
#define TOOLBOX_REFERENCE_H
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RATE 48000
#define BLOCK 256
#define TABLE 1024
enum { QUIET, TONE, CHORD, SCALE, METRO };
typedef struct{
    unsigned mode, serial, count;
    int midi[8], a4, bpm, beats, sub, ramp, timbre, down, volume;
} Command;
typedef struct{
    unsigned serial, sequence, current_tick, bars;
    uint64_t frame, next_tick;
    float phase[8],gain;
} Voice;
static float wave[TABLE+1];
/* Same DAC range as Trainer; digital reference level has headroom. */
static inline unsigned reference_attenuation(int level){
    static const unsigned levels[]={255,100,92,84,76,68,60,52,44,36,28};
    return levels[level<0?0:level>10?10:level];
}
static inline void reference_init(void){
    for(int i=0;i<=TABLE;++i)wave[i]=sinf(2.f*(float)M_PI*i/TABLE);
}
static inline float sine(float p){
    unsigned i=(unsigned)p;return wave[i]+(wave[i+1]-wave[i])*(p-i);
}
static inline void phase_advance(float *p,float step){*p+=step;while(*p>=TABLE)*p-=TABLE;}
static inline void render_reference(Voice *v,const Command *c,int32_t pcm[BLOCK*2]){
    if(v->serial!=c->serial){memset(v,0,sizeof *v);v->serial=c->serial;}
    unsigned count=c->count>8?8:c->count;
    float step[8]={0};
    for(unsigned n=0;n<count;++n)step[n]=(float)(c->a4*exp2((c->midi[n]-69)/12.)*TABLE/RATE);
    for(int i=0;i<BLOCK;++i,++v->frame){
        float value=0,target=0;
        if(c->mode==METRO){
            unsigned sub=c->sub>0?(unsigned)c->sub:1,beats=c->beats>0?(unsigned)c->beats:1;
            if(v->frame>=v->next_tick){
                if(v->current_tick&&v->current_tick%(sub*beats)==0)++v->bars;
                int bpm=c->bpm+(c->ramp?(int)(v->bars/4)*c->ramp:0);if(bpm>300)bpm=300;if(bpm<20)bpm=20;
                v->sequence=v->current_tick++;
                v->next_tick=v->frame+(uint64_t)RATE*60/(bpm*sub);
                v->phase[0]=0;v->phase[1]=0;
            }
            uint64_t elapsed=(uint64_t)(v->phase[1]);
            if(elapsed<1200){
                unsigned accent=v->sequence%(beats*sub)==0?2:v->sequence%sub==0?1:0;
                value=sine(v->phase[0])*(1.f-(float)elapsed/1200)*(.50f+.25f*accent);
                phase_advance(&v->phase[0],(accent==2?1760.f:accent==1?1320.f:880.f)*TABLE/RATE);
                target=1;
            }
            v->phase[1]+=1.f;
        }else if(c->mode!=QUIET&&count){
            unsigned start=0,end=count;
            if(c->mode==SCALE&&count>1){
                unsigned n=(unsigned)(v->frame/(RATE/2))%(2*count-2);
                if(c->down)n=(n+count-1)%(2*count-2);
                start=n<count?n:2*count-2-n;end=start+1;
                target=v->frame%(RATE/2)<RATE*45/100?1:0;
            }else target=1;
            for(unsigned n=start;n<end;++n){
                float p=v->phase[n],harm=p*2;while(harm>=TABLE)harm-=TABLE;
                value+=sine(p)*(c->timbre?.78f:1.f)+(c->timbre?.22f*sine(harm):0.f);
                phase_advance(&v->phase[n],step[n]);
            }
            value/=(float)(end-start);
        }
        v->gain+=(target-v->gain)*.005f;
        pcm[i*2]=pcm[i*2+1]=(int32_t)(value*v->gain*(c->volume>0?1717986918.f:0.f));
    }
}
#endif
