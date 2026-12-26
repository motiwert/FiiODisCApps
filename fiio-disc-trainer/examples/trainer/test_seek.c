// Host diagnostic WAV probe: emulate alternative undocumented seek ABIs.
#include "music.c"
#include <assert.h>
static SeekUnit emulated_unit;
static int raw_duration;
static FILE *probe;
static char probe_path[PATH_MAX];
static bool rejected;
static int probe_info(char *path,struct MediaInfo **info){
    *info=calloc(1,sizeof **info);assert(*info);
    (*info)->duration=raw_duration;(*info)->sampleRate=44100;(*info)->channels=2;
    return 1;
}
static int probe_open(char *path,char *mode,char *suffix,int rate){
    assert(!probe);snprintf(probe_path,sizeof probe_path,"%s",path);
    probe=fopen(path,"rb");assert(probe);
    unsigned char wav[44];assert(fread(wav,1,sizeof wav,probe)==sizeof wav);
    assert(!memcmp(wav,"RIFF",4)&&!memcmp(wav+8,"WAVE",4));
    return 42;
}
static int probe_close(int handle){assert(handle==42&&probe);fclose(probe);probe=NULL;return 0;}
static int probe_seek(int handle,double value){
    assert(handle==42&&probe);
    if(rejected)return -1;
    double ms=0;
    switch(emulated_unit){
        case SEEK_FRACTION:ms=value*4000;break;
        case SEEK_SECONDS:ms=value*1000;break;
        case SEEK_PERCENT:ms=value*40;break;
        case SEEK_MILLISECONDS:ms=value;break;
        case SEEK_DURATION_UNITS:ms=value*4000/raw_duration;break;
        default:return -1;
    }
    if(ms<0||ms>4000)return -1;
    assert(!fseek(probe,44+(long)(ms*44.1)*4,SEEK_SET));
    return 0;
}
static int probe_read(int handle,char *target,int capacity){
    assert(handle==42&&probe);int32_t *pcm=(int32_t*)target;
    unsigned n=0;
    for(;n<(unsigned)capacity/8;n++){
        unsigned char pair[4];if(fread(pair,1,4,probe)!=4)break;
        for(int c=0;c<2;c++){int16_t sample=(int16_t)(pair[2*c]|pair[2*c+1]<<8);pcm[2*n+c]=(int32_t)sample*65536;}
    }
    return n?(int)(n*8):-1;
}
int main(void){
    decoder_api decoder={.info=probe_info,.open=probe_open,.close=probe_close,.seek=probe_seek,.read=probe_read};
    for(int i=SEEK_FRACTION;i<=SEEK_DURATION_UNITS;i++){
        emulated_unit=i;raw_duration=i==SEEK_SECONDS?4:i==SEEK_DURATION_UNITS?4000000:4000;
        SeekCalibration c=seek_calibrate(&decoder);
        assert(c.unit==emulated_unit);assert(seek_duration_ms(c,raw_duration)==4000);
        assert(seek_duration_ms(c,raw_duration*60)==240000);
        assert(!probe&&access(probe_path,F_OK)!=0);
    }
    rejected=true;assert(seek_calibrate(&decoder).unit==SEEK_UNVERIFIED);
    assert(!probe&&access(probe_path,F_OK)!=0);
    decoder.seek=NULL;assert(seek_calibrate(&decoder).unit==SEEK_UNVERIFIED);
    puts("Decoder seek ABI probe: fraction, seconds, percent, milliseconds, duration units and unsupported seek passed");
}
