#include "wired_preview.h"
#include "disc_hw.h"
#include <asoundlib.h>
#include <sound/asound.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t cancelled;
static void cancel(int signal_number){(void)signal_number;cancelled=1;}

int wired_preview_file(const recording *r,int progress_fd){
    if(!record_native(r)||r->fd<0||!r->sealed)return EINVAL;
    cancelled=0;
    signal(SIGTERM,cancel);signal(SIGINT,cancel);signal(SIGHUP,cancel);
    disc_hw_audio *dac=NULL;
    struct pcm *pcm=NULL;
    int error=EIO;
    if(disc_hw_audio_open(&dac,r->rate)!=0||!dac)goto end;
    // Same low attenuation level used by the other DISC apps (2/10).
    if(disc_hw_audio_set_attenuation(dac,92,92)!=0)goto end;
    struct pcm_config config={.channels=2,.rate=r->rate,.period_size=r->rate/50,
        .period_count=4,.format=PCM_FORMAT_S32_LE,.start_threshold=1};
    pcm=pcm_open(DISC_HW_PCM_CARD,DISC_HW_PCM_DEVICE,PCM_OUT,&config);
    if(!pcm||!pcm_is_ready(pcm))goto end;
    unsigned char raw[4096*2];
    int32_t samples[2*1024];
    unsigned frame=record_frame_bytes(r),sample=r->sample_bytes;
    uint32_t sent=0;
    while(sent<r->bytes&&!cancelled){
        unsigned frames=(r->bytes-sent)/frame;
        if(frames>1024)frames=1024;
        size_t bytes=frames*frame;
        ssize_t n=pread(r->fd,raw,bytes,(off_t)44+sent);
        if(n<0&&errno==EINTR)continue;
        if(n!=(ssize_t)bytes)goto end;
        for(unsigned i=0;i<frames*2;++i){
            uint32_t a=0;
            for(unsigned j=0;j<sample;++j)a|=(uint32_t)raw[i*sample+j]<<(8*j);
            samples[i]=(int32_t)(a<<(8*(4-sample)));
        }
        unsigned done=0;
        while(done<frames&&!cancelled){
            int wrote=pcm_writei(pcm,samples+2*done,frames-done);
            if(wrote<0|| (unsigned)wrote>frames-done)goto end;
            // tinyalsa 1.1.1 can return zero after a full blocking write.
            done+=wrote?(unsigned)wrote:frames-done;
        }
        if(cancelled)break;
        sent+=bytes;
        if(send(progress_fd,&sent,sizeof sent,MSG_NOSIGNAL)!=(ssize_t)sizeof sent)goto end;
    }
    if(!cancelled){
        int result;
        do {result=ioctl(pcm_get_file_descriptor(pcm),SNDRV_PCM_IOCTL_DRAIN);}
        while(result<0&&errno==EINTR&&!cancelled);
        if(result<0&&!cancelled)goto end;
    }
    error=0;
end:
    if(pcm){pcm_stop(pcm);pcm_close(pcm);}
    if(dac)disc_hw_audio_close(dac);
    return error;
}
