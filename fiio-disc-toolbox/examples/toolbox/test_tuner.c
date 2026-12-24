#include "tuner.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void fill(int16_t *x,unsigned n,unsigned rate,double hz,int shape){
    for(unsigned i=0;i<n;++i){
        double p=2*M_PI*hz*i/rate;
        double v=shape==2?.12*sin(p)+.53*sin(2*p)+.24*sin(3*p):shape==1?.52*sin(p)+.27*sin(2*p)+.12*sin(3*p):.8*sin(p);
        x[i]=(int16_t)(v*22000);
    }
}
int main(void){
    int16_t x[TUNER_MAX_SAMPLES];
    for(unsigned rate=8000;rate<=16000;rate*=2){
        unsigned n=rate*128/1000;
        for(int midi=33;midi<=88;++midi){
            double hz=440*exp2((midi-69)/12.);
            for(int shape=0;shape<=2;++shape){
                fill(x,n,rate,hz,shape);
                TunerPitch p=tuner_detect(x,n,rate);
                double err=p.hz?1200*log2(p.hz/hz):10000;
                if(fabs(err)>7)fprintf(stderr,"rate %u midi %d shape %d: expected %.2f got %.2f (%.1f cents)\n",rate,midi,shape,hz,p.hz,err);
                assert(p.hz&&fabs(err)<12);
            }
        }
        for(int cents=-35;cents<=35;cents+=5){
            double hz=440*exp2(cents/1200.);
            fill(x,n,rate,hz,1);
            TunerPitch p=tuner_detect(x,n,rate);
            assert(tuner_note(p.hz,440)==69);
            assert(fabs(tuner_cents(p.hz,69,440)-cents)<4);
        }
        memset(x,0,n*sizeof *x);assert(tuner_detect(x,n,rate).hz==0);
        for(unsigned i=0;i<n;++i)x[i]=1000;
        assert(tuner_detect(x,n,rate).hz==0);
        uint32_t rnd=1;
        for(unsigned i=0;i<n;++i){rnd=rnd*1664525+1013904223;x[i]=(int16_t)(rnd>>16);}
        assert(tuner_detect(x,n,rate).hz==0);
        /* Byte fragmentation, overlap, and rate reset. */
        TunerStream s;assert(tuner_stream_init(&s,rate));
        fill(x,n,rate,196,1);
        for(unsigned i=0;i<n;++i){
            unsigned char b[]={x[i]&255,(uint16_t)x[i]>>8};
            tuner_stream_feed(&s,b,1);tuner_stream_feed(&s,b+1,1);
        }
        TunerPitch p;assert(tuner_stream_measure(&s,&p));assert(fabs(p.hz-196)<1);
        assert(!tuner_stream_measure(&s,&p));
        assert(!tuner_stream_init(&s,44100));
    }
    puts("BT tuner: 336 isolated fundamental/harmonic tests, calibrated cents, silence, noise and split PCM passed");return 0;
}
