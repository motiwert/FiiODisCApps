#include "capture.h"
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    void *lib;
    int (*open)(void**,const char*,int,int);
    int (*set_params)(void*,int,int,unsigned,unsigned,int,unsigned);
    long (*readi)(void*,void*,unsigned long);
    int (*prepare)(void*);
    int (*start)(void*);
    int (*close)(void*);
    int (*drop)(void*);
} AudioAPI;
static bool load(AudioAPI *a)
{
    memset(a,0,sizeof *a);a->lib=dlopen("libasound.so.2",RTLD_NOW|RTLD_LOCAL);
    if(!a->lib)return false;
    a->open=dlsym(a->lib,"snd_pcm_open");
    a->set_params=dlsym(a->lib,"snd_pcm_set_params");
    a->readi=dlsym(a->lib,"snd_pcm_readi");
    a->prepare=dlsym(a->lib,"snd_pcm_prepare");
    a->start=dlsym(a->lib,"snd_pcm_start");
    a->close=dlsym(a->lib,"snd_pcm_close");
    a->drop=dlsym(a->lib,"snd_pcm_drop");
    return a->open&&a->set_params&&a->readi&&a->prepare&&a->start&&a->close&&a->drop;
}
static void put16(unsigned char *p,unsigned v){p[0]=v;p[1]=v>>8;}
static void put32(unsigned char *p,uint32_t v){for(int i=0;i<4;i++)p[i]=v>>(8*i);}
int wav_header(FILE *f,unsigned rate,unsigned channels,unsigned bits,uint32_t bytes)
{
    if(!rate||!channels||(bits!=16&&bits!=24&&bits!=32)||bytes>UINT32_MAX-36)return EINVAL;
    unsigned frame=channels*(bits/8);
    unsigned char h[44]={0};
    memcpy(h,"RIFF",4);put32(h+4,36+bytes);memcpy(h+8,"WAVEfmt ",8);
    put32(h+16,16);put16(h+20,1);put16(h+22,channels);
    put32(h+24,rate);put32(h+28,rate*frame);put16(h+32,frame);put16(h+34,bits);
    memcpy(h+36,"data",4);put32(h+40,bytes);
    if(fseek(f,0,SEEK_SET)||fwrite(h,1,44,f)!=44)return EIO;
    return 0;
}
void capture_init(Capture *c,CaptureDevice device,const char *card,bool recording)
{
    c->device=device;c->card=card;c->record=recording;c->bluetooth=false;c->receiver=false;
    c->pcm_path[0]=0;c->bt_rate=c->bt_channels=c->bt_bits=c->bt_sample_bytes=0;c->bt_format[0]=c->bt_codec[0]=0;
    atomic_init(&c->cancel,false);atomic_init(&c->done,false);
    atomic_init(&c->rate,0);atomic_init(&c->channels,0);atomic_init(&c->bits,0);
    atomic_init(&c->frames,0);atomic_init(&c->peak_l,0);atomic_init(&c->peak_r,0);
    atomic_init(&c->max_l,0);atomic_init(&c->max_r,0);atomic_init(&c->max_peak,0);atomic_init(&c->overruns,0);
    c->filename[0]=0;c->status[0]=0;
}
void measure_frames(Capture *c,const void *buf,unsigned frames,unsigned channels,unsigned bits)
{
    unsigned peak[2]={0,0};
    for(unsigned i=0;i<frames;i++)for(unsigned j=0;j<channels;j++){
        unsigned n=i*channels+j;
        const unsigned char *sample=(const unsigned char*)buf+n*(bits/8);
        uint32_t raw=0;for(unsigned k=0;k<bits/8;k++)raw|=(uint32_t)sample[k]<<(8*k);
        int64_t x=raw;uint64_t full=1ULL<<(bits-1);
        if(raw>=full)x-=(int64_t)(full*2);
        unsigned p=(unsigned)((uint64_t)(x<0?-x:x)*1000/full);
        if(p>peak[j])peak[j]=p;
    }
    if(channels==1)peak[1]=peak[0];
    atomic_store(&c->peak_l,peak[0]);atomic_store(&c->peak_r,peak[1]);
    if(peak[0]>atomic_load(&c->max_l))atomic_store(&c->max_l,peak[0]);
    if(peak[1]>atomic_load(&c->max_r))atomic_store(&c->max_r,peak[1]);
    unsigned highest=peak[0]>peak[1]?peak[0]:peak[1];
    if(highest>atomic_load(&c->max_peak))atomic_store(&c->max_peak,highest);
}
static uint64_t ms(void)
{
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
/* Test the actual hardware PCM, without using a conversion plugin. Try common
 * native formats, stereo first, then mono. No mixer/control writes. */
static void *configure(Capture *c,AudioAPI *a,int *error)
{
    const unsigned rates[]={48000,44100,96000,32000,16000,8000};
    char dev[32];snprintf(dev,sizeof dev,"hw:%u,%u",c->device.card,c->device.device);
    uint64_t deadline=ms()+3500;
    for(unsigned b=16;b<=32;b+=8)for(unsigned ch=2;ch>=1;ch--)
        for(unsigned r=0;r<sizeof rates/sizeof rates[0];r++){
            if(atomic_load(&c->cancel)||ms()>deadline){*error=-ECANCELED;return NULL;}
            void *p=NULL;*error=a->open(&p,dev,1,1); /* capture, nonblocking */
            if(*error<0)return NULL;
            int format=b==16?2:b==24?32:10; /* S16_LE / S24_3LE / S32_LE */
            *error=a->set_params(p,format,3,ch,rates[r],0,80000);
            if(*error==0){
                *error=a->start(p);
                if(*error==0){
                    atomic_store(&c->channels,ch);atomic_store(&c->rate,rates[r]);atomic_store(&c->bits,b);
                    return p;
                }
            }
            a->close(p);
        }
    return NULL;
}
void *capture_run(void *arg)
{
    Capture *c=arg;AudioAPI a;void *pcm=NULL;FILE *wav=NULL;
    int err=0;uint32_t bytes=0;unsigned count=0;const char *failure=NULL;
    unsigned rate=0,ch=0,bits=0,frame_bytes=0;
    if(!load(&a)){failure="ALSA capture API unavailable";goto end;}
    pcm=configure(c,&a,&err);
    if(!pcm){
        if(atomic_load(&c->cancel))failure="Canceled";
        else {snprintf(c->status,sizeof c->status,"Cannot open/configure PCM: %s",strerror(-err));}
        goto end;
    }
    rate=atomic_load(&c->rate);ch=atomic_load(&c->channels);bits=atomic_load(&c->bits);frame_bytes=ch*(bits/8);
    if(c->record&&!atomic_load(&c->cancel)){
        wav=new_card_file(c->card,"capture-test","wav",c->filename,sizeof c->filename);
        if(!wav){failure="Cannot write TF card";goto end;}
        if(wav_header(wav,rate,ch,bits,0)){failure="Cannot write WAV header";goto end;}
    }
    uint64_t deadline=ms()+(c->record?10500:15500),last=ms();
    unsigned limit=rate*(c->record?10:15);
    int32_t buffer[2048]; /* 1024 stereo frames at 32 bit */
    while(!atomic_load(&c->cancel)&&count<limit&&ms()<deadline){
        unsigned wanted=limit-count>1024?1024:limit-count;
        long n=a.readi(pcm,buffer,wanted);
        if(n==0||n==-EAGAIN||n==-EINTR){
            if(ms()-last>2000){failure="No PCM frames received";break;}
            usleep(5000);continue;
        }
        if(n==-EPIPE||n==-ESTRPIPE){
            unsigned overruns=atomic_fetch_add(&c->overruns,1);
            if(overruns>=5||a.prepare(pcm)<0||a.start(pcm)<0){failure="Capture overrun recovery failed";break;}
            usleep(5000);continue;
        }
        if(n<0||(unsigned long)n>wanted){
            snprintf(c->status,sizeof c->status,"PCM read failed: %s",n<0?strerror((int)-n):"invalid frame count");
            break;
        }
        last=ms();measure_frames(c,buffer,(unsigned)n,ch,bits);
        if(wav){
            size_t written=fwrite(buffer,frame_bytes,(size_t)n,wav);
            bytes+=(uint32_t)written*frame_bytes;
            if(written!=(size_t)n){failure="TF card write failed";break;}
        }
        count+=(unsigned)n;atomic_store(&c->frames,count);
    }
    if(!failure&&!c->status[0]){
        if(!count&&!atomic_load(&c->cancel))failure="No PCM frames received";
        else if(atomic_load(&c->cancel))failure="Stopped";
        else if(count<limit)failure="Capture time limit reached";
        else failure="Capture completed";
    }
end:
    if(pcm){a.drop(pcm);a.close(pcm);}
    if(wav){
        bool invalid=fflush(wav)!=0;
        if(!invalid&&ftruncate(fileno(wav),(off_t)44+bytes))invalid=true;
        if(!invalid&&wav_header(wav,rate,ch,bits,bytes))invalid=true;
        if(fclose(wav))invalid=true;
        if(invalid)failure="WAV incomplete - check TF card";
    }
    if(a.lib)dlclose(a.lib);
    if(failure)snprintf(c->status,sizeof c->status,"%s",failure);
    atomic_store(&c->done,true);
    return NULL;
}

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#ifndef MIC_PCM_TOOL
#define MIC_PCM_TOOL "/usr/bin/bluealsa-cli"
#endif
void capture_init_bt(Capture *c,const char *path,unsigned rate,const char *card,bool recording)
{
    CaptureDevice dev={.name="Bluetooth headset microphone"};
    capture_init(c,dev,card,recording);c->bluetooth=true;c->bt_rate=rate;c->bt_channels=1;c->bt_bits=16;c->bt_sample_bytes=2;
    strcpy(c->bt_format,"S16_LE");
    snprintf(c->pcm_path,sizeof c->pcm_path,"%s",path?path:"");
}
void capture_init_rx(Capture *c,const char *path,unsigned rate,const char *format,const char *codec,const char *card,bool recording)
{
    capture_init_bt(c,path,rate,card,recording);c->receiver=true;c->bt_channels=2;
    snprintf(c->device.name,sizeof c->device.name,"Bluetooth A2DP receiver");
    snprintf(c->bt_format,sizeof c->bt_format,"%s",format);
    snprintf(c->bt_codec,sizeof c->bt_codec,"%s",codec);
    c->bt_bits=!strcmp(format,"S16_LE")?16:(!strcmp(format,"S24_3LE")||!strcmp(format,"S24_LE"))?24:!strcmp(format,"S32_LE")?32:0;
    c->bt_sample_bytes=!strcmp(format,"S24_LE")?4:c->bt_bits/8;
}
static void stop_voice(pid_t pid)
{
    if(pid<=0)return;
    kill(-pid,SIGTERM);
    for(unsigned i=0;i<50;i++){
        pid_t result=waitpid(pid,NULL,WNOHANG);
        if(result==pid||(result<0&&errno==ECHILD))return;
        usleep(10000);
    }
    kill(-pid,SIGKILL);
    while(waitpid(pid,NULL,0)<0&&errno==EINTR){}
}
void *capture_run_bt(void *arg)
{
    Capture *c=arg;
    unsigned rate=c->bt_rate,ch=c->bt_channels,bits=c->bt_bits,sample=c->bt_sample_bytes,count=0;
    unsigned in_frame=ch*sample,out_frame=ch*(bits/8),limit=rate*(c->record?10:15);
    uint32_t bytes=0;FILE *wav=NULL;const char *msg=NULL;
    int fd=-1,sockets[2];pid_t pid=-1;
    if((c->receiver?(rate<8000||rate>192000||ch!=2):(rate!=8000&&rate!=16000))||!c->pcm_path[0]||!out_frame||!in_frame){msg="Unsupported Bluetooth PCM";goto end;}
    if(access(MIC_PCM_TOOL,X_OK)){msg="BlueALSA capture tool unavailable";goto end;}
    if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,sockets)){msg="Cannot open Bluetooth stream";goto end;}
    if(fcntl(sockets[0],F_SETFL,O_NONBLOCK)<0){close(sockets[0]);close(sockets[1]);msg="Cannot configure Bluetooth stream";goto end;}
    pid_t parent=getpid();pid=fork();
    if(pid==0){
        setpgid(0,0);signal(SIGTERM,SIG_DFL);signal(SIGINT,SIG_DFL);signal(SIGPIPE,SIG_DFL);
        prctl(PR_SET_PDEATHSIG,SIGTERM);if(getppid()!=parent)_exit(127);
        int in=open("/dev/null",O_RDONLY|O_CLOEXEC);
        if(in<0||dup2(in,0)<0||dup2(sockets[1],1)<0)_exit(127);
        execl(MIC_PCM_TOOL,MIC_PCM_TOOL,"open",c->pcm_path,(char*)NULL);_exit(127);
    }
    close(sockets[1]);fd=sockets[0];
    if(pid<0){msg="Cannot start Bluetooth capture";goto end;}
    setpgid(pid,pid);
    /* Preserve native rate/channels/precision. Pack padded 24-bit to WAV. */
    uint64_t last=ms(),deadline=last+(c->receiver?30000:5000)+(c->record?11500:16500);
    unsigned char buffer[8192];unsigned pending=0;
    while(!atomic_load(&c->cancel)&&count<limit&&ms()<deadline){
        struct pollfd p={.fd=fd,.events=POLLIN};
        int ready=poll(&p,1,100);
        if(ready<0&&errno==EINTR)continue;
        if(ready<0){msg="Bluetooth audio poll failed";break;}
        if(!ready){if(ms()-last>(count?5000:(c->receiver?30000:5000))){msg="No Bluetooth audio received";break;}continue;}
        unsigned want=(limit-count>1024?1024:limit-count)*in_frame-pending;
        ssize_t n=read(fd,(unsigned char*)buffer+pending,want);
        if(n<0&&(errno==EAGAIN||errno==EINTR))continue;
        if(n<=0){msg=count?"Bluetooth audio stream ended":"Cannot open Bluetooth PCM";break;}
        last=ms();unsigned total=(unsigned)n+pending,frames=total/in_frame;
        if(frames){
            if(!count){
                atomic_store(&c->channels,ch);atomic_store(&c->bits,bits);atomic_store(&c->rate,rate);
                if(c->record){
                    wav=new_card_file(c->card,"capture-test","wav",c->filename,sizeof c->filename);
                    if(!wav){msg="Cannot write TF card";break;}
                    if(wav_header(wav,rate,ch,bits,0)){msg="Cannot write WAV header";break;}
                }
            }
            if(in_frame!=out_frame)
                for(unsigned i=0;i<frames*ch;i++)memmove(buffer+i*(bits/8),buffer+i*sample,bits/8);
            measure_frames(c,buffer,frames,ch,bits);
            if(wav){
                size_t written=fwrite(buffer,out_frame,frames,wav);bytes+=(uint32_t)written*out_frame;
                if(written!=frames){msg="TF card write failed";break;}
            }
            count+=frames;atomic_store(&c->frames,count);
        }
        pending=total%in_frame;
        if(pending)memmove(buffer,buffer+total-pending,pending);
    }
    if(!msg)msg=atomic_load(&c->cancel)?"Stopped":count==limit?"Capture completed":count?"Capture time limit reached":"No Bluetooth audio received";
end:
    if(fd>=0)close(fd);
    stop_voice(pid);
    if(wav){
        bool invalid=fflush(wav)!=0;
        if(!invalid&&ftruncate(fileno(wav),(off_t)44+bytes))invalid=true;
        if(!invalid&&wav_header(wav,rate,ch,bits,bytes))invalid=true;
        if(fclose(wav))invalid=true;
        if(invalid)msg="WAV incomplete - check TF card";
    }
    snprintf(c->status,sizeof c->status,"%s",msg?msg:"Bluetooth capture failed");
    atomic_store(&c->done,true);return NULL;
}
