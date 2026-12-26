// Run the real streaming loop against a scripted decoder and stereo output.
#include "music.c"
#include <assert.h>
static int remaining, received, drains, terminal, empty, reads;
static bool cancel_at_end, fail_write, fail_drain, change_controls,pause_test;
static unsigned silence_blocks,saved_position;
static int saved_reads;
#ifdef TRAINER
static bool seek_test,seek_pause,seek_sent,seek_back,back_sent;
static unsigned seek_count,discard_count,after_seek_silence;
static int fake_seek(int handle,double position){
    assert(handle==42&&position==(seek_count?1000:3000));
    seek_count++;
    remaining=received=8192;
    return (int)position;
}
int audio_out_discard(audio_out *out){discard_count++;return 0;}
#endif
static int32_t sample(int i){ return i%2 ? INT32_MAX-i : INT32_MIN+i; }

static int decode(int handle,char *buf,int capacity){
    assert(handle==42 && ++reads<1000);
    if(empty){empty--;return 0;}
    if(!remaining){
        if(cancel_at_end)atomic_store(&stop_requested,true);
        return terminal;
    }
    int n=remaining<317?remaining:317;
    assert(n*8<=capacity);
    int32_t *p=(int32_t *)buf;
    for(int i=0;i<n;i++){
        p[2*i]=sample(remaining-i);
        p[2*i+1]=remaining-i;
    }
    remaining-=n;
#ifdef TRAINER
    if(change_controls){
        set_pitch(reads%2 ? -100 : 100);
        set_fine_pitch(reads%2 ? -100 : 100);
        set_speed(reads%2 ? 1000 : 0);
    }
#endif
    return n*8;
}
int audio_out_write(audio_out *out,const int32_t *p,unsigned n){
    assert(n && n<=1024);
    if(fail_write)return -1;
#ifdef TRAINER
    if(seek_test&&seek_count&&atomic_load(&pause_requested)){
        assert(atomic_load(&position_ms)==3000);
        for(unsigned i=0;i<2*n;i++)assert(!p[i]);
        after_seek_silence++;
        music_pause(false);return 0;
    }
#endif
    if(pause_test&&atomic_load(&pause_requested)){
        assert(music_get_status()==MUSIC_PAUSED&&reads==saved_reads);
        for(unsigned i=0;i<2*n;i++)assert(!p[i]);
        if(!silence_blocks)saved_position=atomic_load(&played_frames);
        assert(atomic_load(&played_frames)==saved_position);
        if(++silence_blocks==3)music_pause(false);
        return 0;
    }
    for(unsigned i=0;i<n;i++){
        if(!change_controls){
            assert(p[2*i+1]==received);
            assert(p[2*i]==sample(received));
        }
        received--;
    }
    if(pause_test&&!silence_blocks){saved_reads=reads;music_pause(true);}
#ifdef TRAINER
    if(seek_test&&!seek_sent){
        seek_sent=true;
        if(seek_pause)music_pause(true);
        assert(music_seek_ms(3000));
    }else if(seek_test&&seek_back&&seek_count==1&&!back_sent){
        back_sent=true;
        assert(music_position_ms()>=3000);
        assert(music_seek_ms(1000));
    }
#endif
    return 0;
}
int audio_out_drain(audio_out *out){
    drains++;
    return fail_drain?-1:0;
}
static music_status play(int frames,int last){
    atomic_store(&stop_requested,false);
    atomic_store(&pause_requested,false);
    atomic_store(&played_frames,0);
    atomic_store(&rewind_threshold,44100*2);
    atomic_store(&status,MUSIC_OPENING);
    silence_blocks=0;
    decoder_api fake={.read=decode};
#ifdef TRAINER
    source_rate=44100;set_source_clock(0);atomic_store(&seek_requested,-1);
    atomic_store(&duration_ms,seek_test?5000:0);atomic_store(&seek_supported,seek_test);
    atomic_store(&seek_failed,false);
    calibration=(SeekCalibration){SEEK_MILLISECONDS,1000};
    fake.seek=fake_seek;seek_sent=back_sent=false;seek_count=discard_count=after_seek_silence=0;
#endif
#ifdef PLASMA
    capture_begin(48000);
#endif
    reads=drains=0;
    remaining=received=frames;
    terminal=last;
    return stream_track(&fake,42,NULL);
}
int main(void){
    const int sizes[]={1,2,511,512,1023,1024,3583,3584,3585,4096,10471};
    for(unsigned i=0;i<sizeof sizes/sizeof *sizes;i++){
        empty=i%3;
        assert(play(sizes[i],DECODE_EOF)==MUSIC_FINISHED && drains==1 && received==0);
    }
    assert(play(0,DECODE_EOF)==MUSIC_DECODE_ERROR && !drains);
    const int invalid[]={-2,3,4,9,BLOCK_FRAMES*8+8};
    for(unsigned i=0;i<sizeof invalid/sizeof *invalid;i++)
        assert(play(1,invalid[i])==MUSIC_DECODE_ERROR && !drains);
    assert(play(257,0)==MUSIC_FINISHED&&drains==1&&!received);
    pause_test=true;
    assert(play(16384,DECODE_EOF)==MUSIC_FINISHED&&drains==1&&!received&&silence_blocks==3);
    assert(music_at_beginning());
    atomic_store(&played_frames,88200);assert(!music_at_beginning());
    pause_test=false;
    empty=21;
    assert(play(0,0)==MUSIC_DECODE_ERROR && reads==21);
    fprintf(stderr,"Injecting one expected PCM write failure\n");
    fail_write=true;
    assert(play(8192,DECODE_EOF)==MUSIC_OUTPUT_ERROR && !drains);
    fail_write=false;fail_drain=true;
    assert(play(1,DECODE_EOF)==MUSIC_OUTPUT_ERROR && drains==1);
    fail_drain=false;cancel_at_end=true;
    assert(play(23,DECODE_EOF)==MUSIC_STOPPED && !drains);
    cancel_at_end=false;
#ifdef TRAINER
    seek_test=true;
    assert(play(16384,DECODE_EOF)==MUSIC_FINISHED&&seek_count==1&&discard_count==1&&!received&&!after_seek_silence);
    seek_back=true;
    assert(play(16384,DECODE_EOF)==MUSIC_FINISHED&&seek_count==2&&discard_count==2&&!received);
    seek_back=false;seek_pause=true;
    assert(play(16384,DECODE_EOF)==MUSIC_FINISHED&&seek_count==1&&discard_count==1&&!received&&after_seek_silence==1);
    assert(music_position_ms()==5000&&!music_seek_failed());seek_test=seek_pause=false;
    change_controls=true;
    assert(play(50000,DECODE_EOF)==MUSIC_FINISHED && drains==1);
    assert(atomic_load(&semitones)==TRAINER_PITCH_MAX && atomic_load(&tempo)==TRAINER_SPEED_MIN);
    change_controls=false;assert(abs(atomic_load(&fine_cents))==50);set_pitch(0);set_fine_pitch(0);set_speed(100);
#endif
    assert(play(257,DECODE_EOF)==MUSIC_FINISHED && received==0);
#ifdef PLASMA
    VisSnapshot saved={0};assert(music_visual_snapshot(&saved));
    assert(saved.rate==48000&&saved.count==257&&saved.left[0]==32767&&saved.right[0]==0);
    music_stop();assert(music_visual_snapshot(&saved)&&!saved.count&&!saved.rate);
#endif
    puts("Stereo playback, short tracks, decoder errors, pause/resume, EOF and restart passed");
}
