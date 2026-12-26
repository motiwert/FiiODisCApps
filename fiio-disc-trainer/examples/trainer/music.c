#define MAKE_NEW_FIIO_DECODER
#include "fiio_decoder.h"
#include "music.h"
#include "audio_out.h"
#include "export_hq.h"
#include "trainer_limits.h"

#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef FIIO_DECODER_PATH
#define FIIO_DECODER_PATH "/usr/lib/libfiio_decoder.so"
#endif

#define PCM_CHANNELS 2
#define BLOCK_FRAMES 512
#define DECODE_EOF (-1)

typedef struct {
    void *library;
    __typeof__(wzInitAllFileHandle) *init;
    __typeof__(WzCloseAllFileHandle) *shutdown;
    __typeof__(GetAudioMediaInfo) *info;
    __typeof__(AudioCodecOpen) *open;
    __typeof__(AudioCodecRead) *read;
    __typeof__(AudioCodecSeek) *seek;
    __typeof__(AudioCodecClose) *close;
} decoder_api;

typedef struct {
    disc_hw_audio *audio;
    bool exporting;
    int pitch,tempo;
    char path[];
} music_request;

static pthread_t worker;
static bool worker_started;
static atomic_bool stop_requested, pause_requested;
/* Count only real audio handed to the output, saturated at two seconds.
 * Decoder prefetch and the silence used to maintain a paused PCM do not count. */
static atomic_uint played_frames, rewind_threshold=88200;
static atomic_int status;
static atomic_uint position_ms,duration_ms;
static atomic_int seek_requested=-1;
static atomic_bool seek_supported,seek_failed;
static unsigned source_rate=44100;
static uint64_t source_hundredths; /* worker-owned source frames x100 */
static bool pending_seek(void){return atomic_load(&seek_requested)>=0;}
unsigned music_position_ms(void){
    int pending=atomic_load(&seek_requested);
    return pending>=0?(unsigned)pending:atomic_load(&position_ms);
}
unsigned music_duration_ms(void){return atomic_load(&duration_ms);}
bool music_seek_available(void){
    music_status st=music_get_status();
    return (st==MUSIC_PLAYING||st==MUSIC_PAUSED)&&atomic_load(&seek_supported)&&music_duration_ms()>0;
}
bool music_seek_ms(unsigned position){
    if(!music_seek_available())return false;
    unsigned duration=music_duration_ms();
    /* Seeking to the exact final sample is often an EOF; leave one frame. */
    if(position>=duration)position=duration>1?duration-1:0;
    atomic_store(&seek_failed,false);
    atomic_store(&seek_requested,(int)position);
    return true;
}
bool music_seek_failed(void){return atomic_load(&seek_failed);}
static void set_source_clock(unsigned ms){
    source_hundredths=(uint64_t)ms*source_rate/10;
    atomic_store(&position_ms,ms);
}
static void advance_source_clock(unsigned frames,int speed){
    source_hundredths+=(uint64_t)frames*speed;
    uint64_t ms=source_hundredths*10/source_rate;
    unsigned duration=atomic_load(&duration_ms);
    if(duration&&ms>duration)ms=duration;
    atomic_store(&position_ms,(unsigned)(ms>INT_MAX?INT_MAX:ms));
}
bool music_at_beginning(void){
    return atomic_load(&status)!=MUSIC_FINISHED &&
           atomic_load(&played_frames)<atomic_load(&rewind_threshold);
}
void music_pause(bool pause){
    music_status st=atomic_load(&status);
    if(st==MUSIC_OPENING||st==MUSIC_PLAYING)atomic_store(&pause_requested,pause);
}

static atomic_uint export_progress_word;
static atomic_int export_result;
static atomic_uint attenuation = 72;   // DAC 默认衰减，等待应用写入当前音量

static bool load_decoder(decoder_api *decoder)
{
    decoder->library = dlopen(FIIO_DECODER_PATH, RTLD_NOW | RTLD_LOCAL);
    if (!decoder->library) {
        fprintf(stderr, "Load FiiO decoder: %s\n", dlerror());
        return false;
    }

    decoder->init = dlsym(decoder->library, "wzInitAllFileHandle");
    decoder->shutdown = dlsym(decoder->library, "WzCloseAllFileHandle");
    decoder->info = dlsym(decoder->library, "GetAudioMediaInfo");
    decoder->open = dlsym(decoder->library, "AudioCodecOpen");
    decoder->read = dlsym(decoder->library, "AudioCodecRead");
    decoder->seek = dlsym(decoder->library, "AudioCodecSeek");
    decoder->close = dlsym(decoder->library, "AudioCodecClose");
    return decoder->init && decoder->shutdown && decoder->info && decoder->open &&
           decoder->read && decoder->close && dlsym(decoder->library, "GetAudioMediaInfoSimple");
}

static void free_media_info(struct MediaInfo *info)
{
    if (!info)
        return;
    free(info->title);
    free(info->artist);
    free(info->album);
    free(info->style);
    free(info->album_artist);
    free(info->data);
    free(info->disc);
    free(info->track);
    free(info->lrc);
    free(info->cue_sheet);
    free(info);
}

#include "seek_probe.h"
static SeekCalibration calibration;
static bool calibration_attempted;

static audio_out *open_output(unsigned int rate, bool bluetooth)
{
    audio_out *output = audio_out_open(rate,bluetooth);
    if (!output)
        fprintf(stderr, "Open music output at %u Hz failed\n", rate);
    return output;
}

// Preserve decoder/DSP position and keep the audio transport ready. Do not
// advance the position or visualization when sending silence during pause.
static int wait_for_play(audio_out *output){
    static const int32_t silence[BLOCK_FRAMES*PCM_CHANNELS]={0};
    while(atomic_load(&pause_requested)&&!atomic_load(&stop_requested)&&!pending_seek()){
        if(audio_out_write(output,silence,BLOCK_FRAMES)!=0)return -1;
        usleep(1000);
    }
    return 0;
}
static int write_frames(audio_out *output, const int32_t *samples, unsigned int frames)
{
    if(wait_for_play(output))return -1;
    if(pending_seek())return 1;
    if (atomic_load(&stop_requested))
        return 0;
    if (audio_out_write(output, samples, frames) != 0) {
        fprintf(stderr, "Write music PCM failed\n");
        return -1;
    }
    unsigned position=atomic_load(&played_frames),limit=atomic_load(&rewind_threshold);
    if(position<limit)atomic_store(&played_frames,frames>=limit-position?limit:position+frames);
    return 0;
}

#include "shift.h"
#include "key_detect.h"
static KeyDetector key_detector={.result=KEY_UNKNOWN,.candidate=KEY_UNKNOWN};
static atomic_int detected_key = KEY_UNKNOWN;
int music_get_key(void){return atomic_load(&detected_key);}
void music_clear_key(void){atomic_store(&detected_key, KEY_UNKNOWN);}
static atomic_int semitones,fine_cents;
static atomic_int tempo=100;
void set_speed(int percent){
    atomic_store(&tempo,percent<TRAINER_SPEED_MIN?TRAINER_SPEED_MIN:percent>TRAINER_SPEED_MAX?TRAINER_SPEED_MAX:percent);
}
void set_pitch(int n){atomic_store(&semitones,n<TRAINER_PITCH_MIN?TRAINER_PITCH_MIN:n>TRAINER_PITCH_MAX?TRAINER_PITCH_MAX:n);}
void set_fine_pitch(int n){atomic_store(&fine_cents,n<TRAINER_FINE_MIN?TRAINER_FINE_MIN:n>TRAINER_FINE_MAX?TRAINER_FINE_MAX:n);}
static int total_pitch(void){return 100*atomic_load(&semitones)+atomic_load(&fine_cents);}
static Shifter dsp;
static int feed(audio_out *out,int32_t *src,int count)
{
    while(count&&!atomic_load(&stop_requested)&&!pending_seek()){
        int take=N-dsp.used;
        if(take>count) take=count;
        memcpy(dsp.in+dsp.used,src,take*sizeof dsp.in[0]);
        dsp.used+=take;
        src+=2*take;
        count-=take;
        if(dsp.used==N){
            int speed=atomic_load(&tempo);
            render(&dsp,total_pitch(),speed);
            int written=write_frames(out,dsp.out,H);
            if(written)return written;
            if(!atomic_load(&stop_requested))advance_source_clock(H,speed);
        }
    }
    return 0;
}

static int flush_tail(audio_out *out)
{
    int left=(dsp.used-M)*100-dsp.fraction;
    while(left>0 && !atomic_load(&stop_requested)&&!pending_seek()){
        memset(dsp.in+dsp.used,0,(N-dsp.used)*sizeof dsp.in[0]);
        int speed=atomic_load(&tempo);
        int count=(left+speed/2)/speed;
        if(!count) break;
        render(&dsp,total_pitch(),speed);
        unsigned frames=count<H?count:H;
        int written=write_frames(out,dsp.out,frames);
        if(written)return written;
        if(!atomic_load(&stop_requested))advance_source_clock(frames,speed);
        left-=H*speed;
    }
    if(wait_for_play(out))return -1;
    if(pending_seek())return 1;
    return atomic_load(&stop_requested) ? 0 : audio_out_drain(out);
}
static music_status stream_track(const decoder_api *decoder, int handle, audio_out *output)
{
    int32_t samples[BLOCK_FRAMES * PCM_CHANNELS];
    memset(&dsp,0,sizeof dsp); dsp.used=M;
    unsigned int empty_reads = 0;
    bool wrote_audio = false;
    while (!atomic_load(&stop_requested)) {
        if(wait_for_play(output))return MUSIC_OUTPUT_ERROR;
        if(atomic_load(&stop_requested))return MUSIC_STOPPED;
        int target=atomic_exchange(&seek_requested,-1);
        if(target>=0){
            int result=decoder->seek?decoder->seek(handle,seek_argument(calibration,(unsigned)target,music_duration_ms())):-1;
            if(result<0){atomic_store(&seek_failed,true);}
            else{
                if(audio_out_discard(output)<0)return MUSIC_OUTPUT_ERROR;
                memset(&dsp,0,sizeof dsp);dsp.used=M;
                set_source_clock((unsigned)target);
                unsigned limit=atomic_load(&rewind_threshold);
                atomic_store(&played_frames,target>=2000?limit:(unsigned)((uint64_t)target*source_rate/1000));
                empty_reads=0;
            }
            continue; /* honor Pause at the new position before reading further */
        }
        int bytes = decoder->read(handle, (char *)samples, sizeof(samples));
        // Stop may arrive while the firmware is reading, including on EOF.
        if (atomic_load(&stop_requested))
            return MUSIC_STOPPED;
        if (bytes == 0 && ++empty_reads <= 20) {
            usleep(5000);
            continue;
        }
        if ((bytes == DECODE_EOF || bytes == 0) && wrote_audio) {
            int result = flush_tail(output);
            if (atomic_load(&stop_requested))
                return MUSIC_STOPPED;
            if(result>0||pending_seek())continue;
            if(result==0&&music_duration_ms())atomic_store(&position_ms,music_duration_ms());
            return result == 0 ? MUSIC_FINISHED : MUSIC_OUTPUT_ERROR;
        }
        const int frame_bytes = PCM_CHANNELS * sizeof(samples[0]);
        if (bytes <= 0 || bytes > (int)sizeof(samples) || bytes % frame_bytes != 0)
            return MUSIC_DECODE_ERROR;
        key_feed(&key_detector, samples, bytes / frame_bytes);
        atomic_store(&detected_key, key_detector.result);
        int fed=feed(output,samples,bytes/frame_bytes);
        if(fed<0)return MUSIC_OUTPUT_ERROR;
        if(fed>0)continue;
        if (!wrote_audio)
            atomic_store(&status, MUSIC_PLAYING);
        wrote_audio = true;
        empty_reads = 0;
    }
    return MUSIC_STOPPED;
}

static music_status play_track(const decoder_api *decoder, music_request *request)
{
    if(!calibration_attempted&&decoder->seek){
        calibration=seek_calibrate(decoder);
        if(!atomic_load(&stop_requested))calibration_attempted=true;
    }
    if(atomic_load(&stop_requested))return MUSIC_STOPPED;
    struct MediaInfo *info = NULL;
    int result = decoder->info(request->path, &info);
    int rate = result > 0 && info ? info->sampleRate : 0;
    int channels = result > 0 && info ? info->channels : 0;
    int raw_duration = result > 0 && info ? info->duration : 0;
    free_media_info(info);
    if (rate <= 0 || (channels != 1 && channels != 2))
        return MUSIC_DECODE_ERROR;

    key_init(&key_detector, rate);
    source_rate=rate;set_source_clock(0);
    atomic_store(&duration_ms,seek_duration_ms(calibration,raw_duration));
    atomic_store(&seek_supported,calibration.unit!=SEEK_UNVERIFIED&&decoder->seek);
    atomic_store(&rewind_threshold,(unsigned)rate*2);
    int handle = decoder->open(request->path, NULL, NULL, 0);
    if (handle < 0)
        return MUSIC_DECODE_ERROR;

    music_status final_status = MUSIC_STOPPED;
    if (!atomic_load(&stop_requested)) {
        audio_out *output = NULL;
        bool bluetooth = request->audio == NULL;
        result = bluetooth ? 0 : disc_hw_audio_set_rate(request->audio, rate);
        // 换采样率会重配 DAC，之后按木鱼当前的全局音量重新写入衰减值。
        if (!bluetooth && result == 0) {
            unsigned int value = atomic_load(&attenuation);
            result = disc_hw_audio_set_attenuation(request->audio, value, value);
        }
        if (result == 0)
            output = open_output(rate,bluetooth);
        else
            fprintf(stderr, "Configure music output at %d Hz: %s\n", rate, strerror(-result));
        final_status = output ? stream_track(decoder, handle, output) : MUSIC_OUTPUT_ERROR;
        audio_out_close(output);
    }
    decoder->close(handle);
    return final_status;
}

typedef struct {const decoder_api *decoder;int handle;} export_context;
static int export_read(void *context,int32_t *pcm,unsigned capacity){
    export_context *c=context;
    for(int retries=0;retries<=20&&!atomic_load(&stop_requested);++retries){
        int bytes=c->decoder->read(c->handle,(char *)pcm,capacity*8);
        if(bytes==DECODE_EOF)return 0;
        if(bytes==0){usleep(5000);continue;}
        if(bytes<0||bytes%8||(unsigned)bytes>capacity*8)return -1;
        return bytes/8;
    }
    return -1;
}
static int export_cancel(void *unused){(void)unused;return atomic_load(&stop_requested);}
static void export_progress(void *unused,int stage,unsigned value){
    (void)unused;atomic_store(&export_progress_word,((unsigned)stage<<28)|(value&0x0fffffff));
}
void music_export_progress(int *stage,unsigned *value){
    unsigned word=atomic_load(&export_progress_word);*stage=word>>28;*value=word&0x0fffffff;
}
int music_export_result(void){return atomic_load(&export_result);}
void music_cancel_export(void){if(music_get_status()==MUSIC_EXPORTING)atomic_store(&stop_requested,true);}
static music_status export_track(const decoder_api *decoder,music_request *request){
    struct MediaInfo *info=NULL;
    int result=decoder->info(request->path,&info);
    int rate=result>0&&info?info->sampleRate:0;
    int channels=result>0&&info?info->channels:0;
    free_media_info(info);
    int final=HQ_DECODE;
    if(rate>0&&(channels==1||channels==2)){
        int handle=decoder->open(request->path,NULL,NULL,0);
        if(handle>=0){
            export_context context={decoder,handle};
            final=hq_export_mp3(request->path,rate,request->pitch,request->tempo,export_read,export_cancel,export_progress,&context);
            decoder->close(handle);
        }
    }
    atomic_store(&export_result,final);
    return final==HQ_OK?MUSIC_EXPORTED:final==HQ_CANCELLED?MUSIC_EXPORT_CANCELLED:MUSIC_EXPORT_FAILED;
}

static void *play_worker(void *argument)
{
    music_request *request = argument;
    decoder_api decoder = {0};
    music_status final_status = MUSIC_DECODER_UNAVAILABLE;
    if (load_decoder(&decoder)) {
        decoder.init();
        final_status = request->exporting?export_track(&decoder,request):play_track(&decoder, request);
        decoder.shutdown();
    }
    if (decoder.library)
        dlclose(decoder.library);
    bool exporting=request->exporting;
    free(request);
    if(exporting&&final_status==MUSIC_DECODER_UNAVAILABLE){
        atomic_store(&export_result,HQ_DECODE);final_status=MUSIC_EXPORT_FAILED;
    }
    atomic_store(&status, !exporting&&atomic_load(&stop_requested) ? MUSIC_STOPPED : final_status);
    return NULL;
}

int music_play(disc_hw_audio *audio, const char *path)
{
    music_stop();
    music_clear_key();
    music_request *request = malloc(sizeof(*request) + strlen(path) + 1);
    if (!request)
        return -ENOMEM;
    request->audio = audio;
    request->exporting=false;
    strcpy(request->path, path);

    atomic_store(&stop_requested, false);
    atomic_store(&status, MUSIC_OPENING);
    int result = pthread_create(&worker, NULL, play_worker, request);
    if (result != 0) {
        free(request);
        atomic_store(&status, MUSIC_STOPPED);
        return -result;
    }
    worker_started = true;
    return 0;
}

int music_export(const char *path,int pitch,int tempo){
    music_stop();
    music_request *request=malloc(sizeof(*request)+strlen(path)+1);
    if(!request)return -ENOMEM;
    request->audio=NULL;request->exporting=true;request->pitch=pitch;request->tempo=tempo;
    strcpy(request->path,path);
    atomic_store(&stop_requested,false);atomic_store(&export_progress_word,0);
    atomic_store(&export_result,HQ_OK);atomic_store(&status,MUSIC_EXPORTING);
    int result=pthread_create(&worker,NULL,play_worker,request);
    if(result){free(request);atomic_store(&export_result,HQ_MEMORY);atomic_store(&status,MUSIC_EXPORT_FAILED);return -result;}
    worker_started=true;return 0;
}
void music_stop(void)
{
    if (worker_started) {
        atomic_store(&stop_requested, true);
        pthread_join(worker, NULL);
        worker_started = false;
    }
    atomic_store(&pause_requested,false);
    atomic_store(&played_frames,0);
    atomic_store(&seek_requested,-1);
    atomic_store(&seek_supported,false);atomic_store(&seek_failed,false);
    atomic_store(&position_ms,0);atomic_store(&duration_ms,0);
    atomic_store(&status, MUSIC_STOPPED);
}

music_status music_get_status(void)
{
    music_status st=atomic_load(&status);
    return (st==MUSIC_OPENING||st==MUSIC_PLAYING)&&atomic_load(&pause_requested)?MUSIC_PAUSED:st;
}

void music_set_attenuation(unsigned int value)
{
    atomic_store(&attenuation, value);
}
