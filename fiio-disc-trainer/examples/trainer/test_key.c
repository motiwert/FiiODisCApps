#include <assert.h>
#include <stdio.h>
#include "key_detect.h"
static KeyDetector d;
int main(void)
{
    for(int key=0;key<24;++key){
        assert(key_transpose(key,12)==key);
        assert(key_transpose(key_transpose(key,-6),6)==key);
        key_init(&d,44100);
        /* Isolated root-position triad, used solely as a pitch test signal. */
        const int steps[]={0,key>=12?3:4,7};
        double hz[3];
        for(int j=0;j<3;++j)hz[j]=440*exp2((48+key%12+steps[j]-69)/12.0);
        for(unsigned block=0;block<900;++block){
            int32_t pcm[512*2];
            for(unsigned n=0;n<512;++n){
                double t=(block*512+n)/44100.;
                double v=.19*sin(2*M_PI*hz[0]*t)+.13*sin(2*M_PI*hz[1]*t)+.15*sin(2*M_PI*hz[2]*t);
                pcm[2*n]=pcm[2*n+1]=(int32_t)(v*2147483647.);
            }
            key_feed(&d,pcm,512);
        }
        printf("key %d -> %d (%u windows)\n",key,d.result,d.windows);
        assert(d.result==key);
    }
    key_init(&d,48000);
    int32_t silence[512*2]={0};
    for(int i=0;i<500;++i)key_feed(&d,silence,512);
    assert(d.result==KEY_UNKNOWN && d.windows==0);
    assert(key_transpose(KEY_UNKNOWN,2)==KEY_UNKNOWN);
    puts("24 isolated major/minor triads, silence and transposition passed");
}
