// Host simulation using the real PCM meter, a short synthesized loop and scripted touch.
#include "music.c"
#include "plasma.h"
#include <assert.h>
static unsigned measure(double hz){
    int32_t block[1024];
    memset(low,0,sizeof low); memset(prev,0,sizeof prev);
    for(int i=0;i<512;i++){
        int32_t x=1e9*sin(2*M_PI*hz*i/48000);
        block[2*i]=x;block[2*i+1]=-x;
    }
    meter(block,512);
    return music_energy();
}
int main(void){
    unsigned bass=measure(90),treble=measure(6000);
    assert((bass>>16)>(treble>>16)*5);
    assert((treble&65535)>(bass&65535)*5);
    assert(!music_energy());
    init_globe();Globe g={0};
    FILE *sound=fopen("build/demo.pcm","wb");assert(sound);
    double notes[]={220,329.63,440,523.25,493.88,392,329.63,246.94};
    for(int i=0;i<200;i++){
        int32_t pcm[3840];
        for(int j=0;j<1920;j++){
            int n=i*1920+j;
            double t=n/48000.,beat=fmod(t,.5),pl=fmod(t,.25);
            double f=notes[(n/12000)%8],a=2*M_PI*f*pl;
            double kick=.48*sin(2*M_PI*(54*beat+3*(1-exp(-beat*43))))*exp(-beat*15);
            double bell=.23*(sin(a)+.38*sin(2*a)+.29*sin(4*a))*exp(-pl*15);
            double hat=.075*sin(2*M_PI*6100*pl)*exp(-pl*110);
            double x=(kick+bell+hat)*fmin(1,(8-t)*5);
            pcm[j*2]=pcm[j*2+1]=x*2147483647.;
            int16_t sample=x*13000;fwrite(&sample,sizeof sample,1,sound);
        }
        for(int k=0;k<1920;k+=480)meter(pcm+2*k,480);
        draw_globe(&g,music_energy(),i>=55&&i<145,180+sine(i*10)*138/1024,180+sine(i*10+256)*138/1024);
        fwrite(frame,sizeof frame,1,stdout);
    }
    fclose(sound);
}
