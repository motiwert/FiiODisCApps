#include <stdint.h>
#include <stdlib.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include "trainer_limits.h"

// Stereo WSOLA with a shared alignment and a polyphase resampler.
/* Keep the search lookbehind even after a maximum-speed input hop.
 * At +12.5 semitones the longest grain reads less than 2.1*(H+OVERLAP)
 * source frames, in addition to its search offset and FIR margin. */
enum { H=1024, M=512, N=H*TRAINER_SPEED_MAX/100+2*M, TAPS=24, PHASES=128, OVERLAP=512 };
typedef struct {
    int32_t in[N][2],tail[OVERLAP][2],out[H*2];
    int used,previous,fraction,started,cached;
    unsigned step;
    int32_t fir[PHASES][TAPS];
    int fade[OVERLAP];
} Shifter;

static void prepare(Shifter *s,int pitch){
    double ratio=pow(2.,pitch/1200.);
    s->step=lround(ratio*65536.);
    s->cached=pitch;
    if(!s->started)for(int i=0;i<OVERLAP;i++)
        s->fade[i]=lround(16384*(1-cos(M_PI*i/(OVERLAP-1))));
    if(!pitch)return;
    // Reduce bandwidth before reading faster than the source sampling rate.
    double cutoff=ratio>1?.925/ratio:1.;
    for(int p=0;p<PHASES;p++){
        double h[TAPS],sum=0;
        for(int k=0;k<TAPS;k++){
            double x=k-(TAPS/2-1)-(double)p/PHASES;
            double sinc=x==0?cutoff:sin(M_PI*x*cutoff)/(M_PI*x);
            double w=0.42+0.5*cos(M_PI*x/12)+.08*cos(M_PI*x/6);
            h[k]=sinc*w;sum+=h[k];
        }
        int total=0;
        for(int k=0;k<TAPS;k++){
            s->fir[p][k]=lround(h[k]*32768/sum);
            total+=s->fir[p][k];
        }
        s->fir[p][TAPS/2-1]+=32768-total;
    }
}
static int32_t filter_sample(const Shifter *s,unsigned pos,int ch){
    int i=pos>>16;
    if(!s->cached)return s->in[i][ch];
    const int32_t *h=s->fir[(pos>>9)&127];
    int64_t sum=0;
    for(int k=0;k<TAPS;k++)sum+=(int64_t)h[k]*s->in[i+k-(TAPS/2-1)][ch];
    sum>>=15;
    return sum>INT32_MAX?INT32_MAX:sum<INT32_MIN?INT32_MIN:(int32_t)sum;
}
// Compare normalized stereo waveforms. Coarse candidates are rescored
// over the complete overlap to avoid locking onto sparse samples.
static double score(const Shifter *s,int k,int stride){
    int64_t dot=0,energy=0;
    for(int j=0;j<OVERLAP;j+=stride){
        int i=k+((j*s->step+32768)>>16);
        for(int c=0;c<2;c++){
            int a=s->tail[j][c]>>19,b=s->in[i][c]>>19;
            dot+=a*b;energy+=a*a+b*b;
        }
    }
    return 2.*dot/(energy+1.)-.000035*abs(k-M);
}
static int align_grain(const Shifter *s){
    int at[3]={M,M,M};
    double best[3]={-2,-2,-2};
    for(int k=16;k<=2*M-16;k+=4){
        double q=score(s,k,8);
        for(int i=0;i<3;i++)if(q>best[i]){
            for(int z=2;z>i;z--){at[z]=at[z-1];best[z]=best[z-1];}
            best[i]=q;at[i]=k;break;
        }
    }
    int start=M;double high=score(s,M,1);
    for(int i=0;i<3;i++)for(int k=at[i]-3;k<=at[i]+3;k++){
        double q=score(s,k,1);
        if(q>high){high=q;start=k;}
    }
    return start;
}
static void render(Shifter *s,int pitch,int speed){
    if(!s->started||pitch!=s->cached)prepare(s,pitch);
    int active=pitch||speed!=100;
    int start=active&&s->started?align_grain(s):M;
    for(int j=0;j<H+OVERLAP;j++){
        unsigned pos=(start<<16)+j*s->step;
        for(int c=0;c<2;c++){
            int64_t x=filter_sample(s,pos,c);
            if(j>=H){s->tail[j-H][c]=x;continue;}
            if(j<OVERLAP&&s->started&&(active||s->previous)){
                int w=s->fade[j];
                x=(x*w+(int64_t)s->tail[j][c]*(32768-w))>>15;
            }
            s->out[2*j+c]=x;
        }
    }
    s->previous=active;s->started=1;
    int advance=H*speed+s->fraction;
    int hop=advance/100;
    s->fraction=advance%100;
    memmove(s->in,s->in+hop,(N-hop)*sizeof s->in[0]);
    s->used=N-hop;
}
