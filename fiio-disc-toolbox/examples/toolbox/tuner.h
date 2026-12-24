#ifndef TOOLBOX_TUNER_H
#define TOOLBOX_TUNER_H
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* YIN difference function, with a fixed comparison window and parabolic
 * interpolation. This detects a single sustained fundamental, not chords. */
#define TUNER_MAX_SAMPLES 2048
#define TUNER_MIN_HZ 55
#define TUNER_MAX_HZ 1600
#define TUNER_MAX_LAG 294

typedef struct { float hz, confidence, rms; } TunerPitch;
typedef struct {
    int16_t ring[TUNER_MAX_SAMPLES];
    unsigned rate, window, pos, count, pending;
    bool odd;
    unsigned char carry;
} TunerStream;

static inline bool tuner_stream_init(TunerStream *s,unsigned rate){
    memset(s,0,sizeof *s);
    if(rate!=8000&&rate!=16000)return false;
    s->rate=rate;s->window=rate*128/1000;
    return true;
}
static inline void tuner_stream_feed(TunerStream *s,const unsigned char *p,size_t size){
    if(!s->window)return;
    while(size--){
        unsigned char b=*p++;
        if(!s->odd){s->carry=b;s->odd=true;continue;}
        s->ring[s->pos]=(int16_t)(s->carry|((unsigned)b<<8));
        s->pos=(s->pos+1)%s->window;s->odd=false;
        if(s->count<s->window)++s->count;
        if(s->pending<s->window)++s->pending;
    }
}
/* Refine coarse period troughs with a short windowed-sinc fractional
 * delay. Integer-lag interpolation alone is biased on high notes at 8 kHz. */
static inline float tuner_fractional_error(const int16_t *x,unsigned n,float lag){
    enum { HALF=8 };
    int k=(int)floorf(lag);
    float f=lag-k,weight[HALF*2],total=0;
    for(int i=0;i<HALF*2;++i){
        float t=i-HALF+1-f;
        float a=(float)M_PI*t;
        weight[i]=fabsf(t)<1e-6f?1.f:fabsf(t)>=HALF?0.f:sinf(a)/a*sinf(a/HALF)/(a/HALF);
        total+=weight[i];
    }
    for(int i=0;i<HALF*2;++i)weight[i]/=total;
    float diff=0,energy=0,sumx=0,sumy=0;unsigned count=0;
    /* Use every second sample for refinement: the full-rate YIN pass has
     * already identified candidates; this only estimates sub-sample lag. */
    for(unsigned j=HALF;j+(unsigned)k+HALF<n;j+=2){
        float y=0;
        for(int i=0;i<HALF*2;++i)y+=weight[i]*x[(int)j+k-HALF+1+i];
        float v=x[j],d=v-y;
        diff+=d*d;energy+=v*v+y*y;sumx+=v;sumy+=y;++count;
    }
    if(count){energy-=(sumx*sumx+sumy*sumy)/count;diff-=(sumx-sumy)*(sumx-sumy)/count;}
    return energy>0?fmaxf(0,diff)/energy:1.f;
}
static inline float tuner_refine(const int16_t *x,unsigned n,unsigned lag,float *error){
    float scores[7];int best=0;
    for(int i=0;i<7;++i){
        scores[i]=tuner_fractional_error(x,n,lag+(i-3)*.25f);
        if(scores[i]<scores[best])best=i;
    }
    float shift=0;
    if(best>0&&best<6){
        float l=scores[best-1],m=scores[best],r=scores[best+1],denom=2*(l+r-2*m);
        if(denom>1e-8f)shift=fmaxf(-.5f,fminf(.5f,(l-r)/denom));
    }
    *error=scores[best];
    return lag+(best-3+shift)*.25f;
}
static inline TunerPitch tuner_detect(const int16_t *samples,unsigned n,unsigned rate){
    TunerPitch result={0};
    if(rate!=8000&&rate!=16000)return result;
    unsigned last=rate/TUNER_MIN_HZ+3,first=rate/TUNER_MAX_HZ;
    if(last>TUNER_MAX_LAG||n<=last+64||n>TUNER_MAX_SAMPLES)return result;
    int64_t sum=0;uint64_t square=0;
    for(unsigned i=0;i<n;++i){int32_t v=samples[i];sum+=v;square+=(uint64_t)(v*v);}
    double mean=(double)sum/n,variance=(double)square/n-mean*mean;
    if(variance<0)variance=0;
    result.rms=(float)sqrt(variance);
    if(result.rms<45)return result; /* discard silence, DC, and quantization noise */
    float curve[TUNER_MAX_LAG+1]={1};
    float cumulative=0;
    unsigned compare=n-last;
    for(unsigned lag=1;lag<=last;++lag){
        float diff=0;
        for(unsigned j=0;j<compare;++j){float delta=(float)samples[j]-samples[j+lag];diff+=delta*delta;}
        cumulative+=diff;
        curve[lag]=cumulative>0?diff*lag/cumulative:1.f;
    }
    float period=0,error=1;
    for(unsigned lag=first;lag<last;++lag){
        if(curve[lag]<0.46f&&curve[lag]<=curve[lag-1]&&curve[lag]<curve[lag+1]){
            float candidate=tuner_refine(samples,n,lag,&error);
            if(error<0.16f){period=candidate;break;}
        }
    }
    if(period<=0)return result;
    float hz=rate/period;
    if(hz<TUNER_MIN_HZ-.5f||hz>TUNER_MAX_HZ+5.f)return result;
    result.hz=hz;result.confidence=1-error;
    return result;
}
static inline bool tuner_stream_measure(TunerStream *s,TunerPitch *result){
    if(!s->window||s->count<s->window||s->pending<s->rate/12)return false;
    int16_t chronological[TUNER_MAX_SAMPLES];
    unsigned tail=s->window-s->pos;
    memcpy(chronological,s->ring+s->pos,tail*sizeof(int16_t));
    memcpy(chronological+tail,s->ring,s->pos*sizeof(int16_t));
    s->pending=0;
    *result=tuner_detect(chronological,s->window,s->rate);
    return true;
}
static inline int tuner_note(float hz,int a4){
    if(hz<=0||a4<=0)return -1;
    return (int)lround(69+12*log2(hz/a4));
}
static inline float tuner_cents(float hz,int midi,int a4){
    return (float)(1200*log2(hz/(a4*exp2((midi-69)/12.))));
}
#endif
