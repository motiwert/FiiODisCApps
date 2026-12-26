// Host-only test. Replace hardware output with a frequency counter.
#include "music.c"
#include <assert.h>
static int frames,crossings,prev,setting,fine_setting,begin,end;
static int32_t tone(int i){return 1e9*sin(2*M_PI*440*i/44100);}
int audio_out_write(audio_out *out,const int32_t *p,unsigned n){
    (void)out;
    for(unsigned i=0;i<n;i++,frames++){
        int x=p[i*2];
        assert(x==p[i*2+1]);
        if(!setting && !fine_setting && atomic_load(&tempo)==100) assert(x==tone(frames));
        if(frames>=begin && frames<end && prev<0 && x>=0) crossings++;
        prev=x;
    }
    return 0;
}
int audio_out_drain(audio_out *out){(void)out;return 0;}
int main(void){
    set_pitch(-100);assert(atomic_load(&semitones)==TRAINER_PITCH_MIN);
    set_pitch(100);assert(atomic_load(&semitones)==TRAINER_PITCH_MAX);
    set_speed(0);assert(atomic_load(&tempo)==TRAINER_SPEED_MIN);
    set_speed(1000);assert(atomic_load(&tempo)==TRAINER_SPEED_MAX);
    set_fine_pitch(-100);assert(atomic_load(&fine_cents)==TRAINER_FINE_MIN);
    set_fine_pitch(100);assert(atomic_load(&fine_cents)==TRAINER_FINE_MAX);
    const int fine_values[]={0,-50,1,50,25};
    for(unsigned f=0;f<sizeof fine_values/sizeof *fine_values;f++){
    fine_setting=fine_values[f];set_fine_pitch(fine_setting);
    for(int speed=TRAINER_SPEED_MIN;speed<=TRAINER_SPEED_MAX;speed+=TRAINER_SPEED_STEP){
    for(setting=TRAINER_PITCH_MIN;setting<=TRAINER_PITCH_MAX;setting++){
        if(fine_setting&&(speed!=25&&speed!=100&&speed!=400))continue;
        if(fine_setting&&(setting!=-12&&setting!=0&&setting!=12))continue;
        /* Exercise each new speed at both octave limits and at zero pitch;
         * retain the original 273 cases and check all pitches at representative extremes. */
        if(setting!=TRAINER_PITCH_MIN && setting!=0 && setting!=TRAINER_PITCH_MAX &&
           !(speed>=50 && speed<=150 && setting>=-6 && setting<=6) &&
           speed!=25 && speed!=100 && speed!=200 && speed!=400)continue;
        frames=crossings=prev=0;source_rate=44100;set_source_clock(0);
        memset(&dsp,0,sizeof dsp);
        dsp.used=M;
        set_pitch(setting);
        set_speed(speed);
        int expected_frames=lround(44100*500.0/speed);
        begin=expected_frames/5;end=expected_frames-begin;
        for(int j=0;j<44100*5;j+=500){
            int32_t buf[1000];
            int n=44100*5-j<500?44100*5-j:500;
            for(int i=0;i<n;i++) buf[2*i]=buf[2*i+1]=tone(j+i);
            assert(!feed(NULL,buf,n));
        }
        assert(!flush_tail(NULL));
        assert(frames==expected_frames);
        assert(abs((int)music_position_ms()-5000)<=1);
        double measured=crossings*44100./(end-begin);
        double expected=440*pow(2.,(100*setting+fine_setting)/1200.);
        printf("%d%% %+d st %+d c %.2f Hz %d frames\n",speed,setting,fine_setting,measured,frames);
        fflush(stdout);
        assert(fabs(measured-expected)<fmax(2.,44100./(end-begin)*2));
    }
    }
}
}
