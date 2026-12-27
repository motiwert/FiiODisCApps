/* Host-only ALSA capture simulator, loaded through the production dlopen API. */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static unsigned seq,channel,bits;
int snd_pcm_open(void **p,const char *name,int direction,int mode)
{
    assert(direction==1&&mode==1);seq=0;
    if(!strcmp(name,"hw:9,9"))return -EBUSY;
    *p=(void*)1;return 0;
}
int snd_pcm_set_params(void *p,int format,int access,unsigned ch,unsigned rate,int resample,unsigned latency)
{
    assert(p&&access==3&&!resample&&latency);channel=ch;bits=format==2?16:32;
    /* Exercise format/rate/channel negotiation rather than accepting first. */
    return format==2&&ch==1&&rate==44100?0:-EINVAL;
}
int snd_pcm_start(void *p){assert(p);return 0;}
int snd_pcm_prepare(void *p){assert(p);return 0;}
int snd_pcm_drop(void *p){assert(p);return 0;}
int snd_pcm_close(void *p){assert(p);return 0;}
long snd_pcm_readi(void *p,void *buffer,unsigned long n)
{
    assert(p&&channel==1&&bits==16);
    switch(seq++){case 0:return -EAGAIN;case 1:return -EPIPE;case 2:return 0;default:break;}
    if(n>311)n=311;
    int16_t *samples=buffer;for(unsigned i=0;i<n;i++)samples[i]=(i&1)?-16384:16384;
    return (long)n;
}
