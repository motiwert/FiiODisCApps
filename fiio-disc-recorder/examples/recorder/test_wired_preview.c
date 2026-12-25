/* Exercise the actual wired playback converter against a stub DAC and ALSA. */
#include "wired_preview.h"
#include "disc_hw.h"
#include <asoundlib.h>
#include <sound/asound.h>
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

struct disc_hw_audio {int opened;};
struct pcm {int opened;};
static struct disc_hw_audio dac;
static struct pcm output;
static unsigned expected_rate, written, drained, mode;
static const int32_t expected[] = {INT32_MIN,0x7f000000,0,-16777216};
int disc_hw_audio_open(disc_hw_audio **p,unsigned rate){
    assert(rate==expected_rate&&!dac.opened);dac.opened=1;*p=&dac;return 0;
}
void disc_hw_audio_close(disc_hw_audio *p){assert(p==&dac&&dac.opened);dac.opened=0;}
int disc_hw_audio_set_attenuation(disc_hw_audio *p,unsigned l,unsigned r){
    assert(p==&dac&&dac.opened&&l==92&&r==92);return 0;
}
struct pcm *pcm_open(unsigned card,unsigned device,unsigned flags,const struct pcm_config *c){
    assert(card==DISC_HW_PCM_CARD&&device==DISC_HW_PCM_DEVICE&&flags==PCM_OUT);
    assert(c->channels==2&&c->rate==expected_rate&&c->format==PCM_FORMAT_S32_LE);
    assert(!output.opened);output.opened=1;return &output;
}
int pcm_is_ready(const struct pcm *p){return p==&output&&output.opened;}
int pcm_stop(struct pcm *p){assert(pcm_is_ready(p));return 0;}
int pcm_close(struct pcm *p){assert(pcm_is_ready(p));output.opened=0;return 0;}
int pcm_get_file_descriptor(const struct pcm *p){assert(pcm_is_ready(p));return 123;}
int ioctl(int fd,unsigned long request,...){assert(fd==123&&request==SNDRV_PCM_IOCTL_DRAIN);drained++;return 0;}
int pcm_writei(struct pcm *p,const void *data,unsigned frames){
    assert(pcm_is_ready(p)&&frames&&written+frames<=2);
    if(mode==2)return -EIO;
    unsigned count=mode==0?frames:1;
    assert(!memcmp(data,expected+2*written,count*2*sizeof(int32_t)));
    written+=count;return mode==0?0:(int)count;
}
int main(void){
    char path[]="/tmp/wired-preview-XXXXXX";int fd=mkstemp(path);assert(fd>=0);unlink(path);
    for(unsigned bytes=2;bytes<=4;bytes++){
        unsigned char raw[16]={0};
        for(unsigned i=0;i<4;i++){
            uint32_t v=(uint32_t)expected[i]>>(8*(4-bytes));
            for(unsigned j=0;j<bytes;j++)raw[i*bytes+j]=(unsigned char)(v>>(j*8));
        }
        assert(pwrite(fd,raw,4*bytes,44)==(ssize_t)(4*bytes));
        recording r={.fd=fd,.sealed=true,.rate=48000,.sample_bytes=bytes,.bytes=4*bytes,
            .format=bytes==2?PCM_S16:bytes==3?PCM_S24_PACKED:PCM_S32};
        expected_rate=r.rate;
        for(mode=0;mode<3;mode++){
            int pair[2];assert(!socketpair(AF_UNIX,SOCK_STREAM,0,pair));
            written=drained=0;
            assert(wired_preview_file(&r,pair[1])==(mode==2?EIO:0));
            assert(!dac.opened&&!output.opened);close(pair[1]);
            uint32_t progress;
            if(mode==2){assert(!drained&&!written&&read(pair[0],&progress,4)==0);}
            else{assert(written==2&&drained==1&&read(pair[0],&progress,4)==4&&progress==r.bytes);}
            close(pair[0]);
        }
    }
    close(fd);puts("Wired preview PCM conversion, partial writes, drain and errors passed");
}
