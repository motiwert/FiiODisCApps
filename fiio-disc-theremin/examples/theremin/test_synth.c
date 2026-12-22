#include "synth.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static int32_t buf[2*BLOCK];
static double check(int x,int y,int octave,int timbre){
    Voice v={0};
    int crossings=0;
    double power=0;
    int32_t prev=0;
    for(int b=0;b<400;b++){
        render(&v,control(x,y,octave,timbre,true),buf);
        for(int i=0;i<BLOCK;i++){
            int32_t a=buf[i*2];
            assert(a==buf[2*i+1]&&abs(a)<=1073741824);
            if(b>=25){
                if(a>=0&&prev<0)crossings++;
                power+=(double)a*a;
            }
            prev=a;
        }
    }
    assert(fabs(crossings-hz(x,octave))<1.2);
    for(int i=0;i<42;i++)render(&v,control(x,y,octave,timbre,false),buf);
    assert(v.gain==0&&buf[255]==0);
    return sqrt(power/RATE);
}
int main(void){
    waves();
    assert(control(-1,-1,0,0,true)==control(0,0,0,0,true));
    assert(control(512,512,0,0,true)==control(359,359,0,0,true));
    assert(hz(60,0)==220&&hz(180,0)==440&&hz(300,0)==880);
    assert(loudness(300)==0&&loudness(60)==1);
    for(int v=0;v<3;v++)for(int o=-1;o<=1;o++)for(int x=60;x<=300;x+=10)
        assert(check(x,74,o,v)>check(x,180,o,v)*4);
    Voice voice={0};
    render(&voice,control(60,110,0,0,true),buf);
    render(&voice,control(300,110,0,0,true),buf);
    assert(voice.increment>220.f*TABLE/RATE&&voice.increment<880.f*TABLE/RATE);
    puts("225 note/voice/range combinations, volume, release and glide passed");
}
