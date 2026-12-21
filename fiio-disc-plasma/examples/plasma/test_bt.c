#include "audio_out.c"
#include <assert.h>
struct pcm *pcm_open(unsigned a,unsigned b,unsigned c,const struct pcm_config*d){abort();}
int pcm_is_ready(const struct pcm*p){abort();}
int pcm_close(struct pcm*p){abort();}
const char *pcm_get_error(const struct pcm*p){abort();}
int pcm_writei(struct pcm*p,const void*b,unsigned n){abort();}
static int expected,received;
static int start(void**p,const char*name,int s,int m){
    assert(strstr(name,"DEV=00:11:22:33:44:55,PROFILE=a2dp"));
    *p=&alsa; return 0;
}
static int config(void*p,int f,int a,unsigned ch,unsigned hz,int r,unsigned l){
    assert(f==10&&ch==2&&hz==44100);return 0;
}
static int end(void*p){return 0;}
static long sink(void*p,const void*buf,unsigned long n){
    const int32_t *samples=buf;
    assert(n<=512);
    for(unsigned i=0;i<n;i++)assert(samples[2*i]==expected&&samples[2*i+1]==-expected);
    received+=n;return n;
}
int main(void){
    alsa.library=&alsa;alsa.pcm_open=start;alsa.pcm_set_params=config;
    alsa.pcm_writei=sink;alsa.pcm_drop=end;alsa.pcm_close=end;
    assert(!audio_out_open(44100,true));
    audio_out_set_bluetooth("00:11:22:33:44:55");
    assert(audio_out_bluetooth_active());
    audio_out *out=audio_out_open(44100,true);
    assert(audio_out_is_bluetooth(out));
    int32_t buf[2048];
    for(int i=0;i<2048;i++)buf[i]=i%2?-32768:32768;
    expected=4096;assert(!audio_out_write(out,buf,1024));
    audio_out_bt_level(0);expected=0;assert(!audio_out_write(out,buf,1024));
    audio_out_bt_level(10);expected=32768;assert(!audio_out_write(out,buf,1024));
    assert(received==3072);audio_out_close(out);
    audio_out_set_bluetooth(NULL);
    assert(!audio_out_open(44100,true));
    puts("BT routing and levels passed");
}
