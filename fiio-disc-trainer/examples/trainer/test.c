// Host-only test. Replace hardware output with a frequency counter.
#include "music.c"
#include <assert.h>
static int frames,crossings,prev,setting;
static int32_t tone(int i){return 1e9*sin(2*M_PI*440*i/44100);}
int audio_out_write(audio_out *out,const int32_t *p,unsigned n){
    (void)out;
    for(unsigned i=0;i<n;i++,frames++){
        int x=p[i*2];
        assert(x==p[i*2+1]);
        if(!setting && atomic_load(&tempo)==100) assert(x==tone(frames));
        if(frames>=44100 && frames<44100*3 && prev<0 && x>=0) crossings++;
        prev=x;
    }
    return 0;
}
int audio_out_drain(audio_out *out){(void)out;return 0;}
int main(void){
    for(int speed=50;speed<=150;speed+=5){
    for(setting=-6;setting<=6;setting++){
        frames=crossings=prev=0;
        memset(&dsp,0,sizeof dsp);
        dsp.used=M;
        set_pitch(setting);
        set_speed(speed);
        for(int j=0;j<44100*5;j+=500){
            int32_t buf[1000];
            for(int i=0;i<500;i++) buf[2*i]=buf[2*i+1]=tone(j+i);
            assert(!feed(NULL,buf,500));
        }
        assert(!flush_tail(NULL));
        assert(frames==lround(44100*500.0/speed));
        printf("%d%% %+d %.2f Hz %d frames\n",speed,setting,crossings/2.,frames);
        assert(fabs(crossings/2.-440*pow(2.,setting/12.))<1.);
    }
    }
}
