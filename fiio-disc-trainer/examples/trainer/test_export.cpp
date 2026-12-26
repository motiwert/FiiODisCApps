#include "export_hq.h"
#include "trainer_limits.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <cstdint>
#include <unistd.h>

struct Input {unsigned pos=0,total=44100*3;bool cancel=false,fail=false;};
static int read_tone(void *ctx,int32_t *pcm,unsigned cap){
    Input *in=(Input*)ctx;
    if(in->fail&&in->pos>2000)return -1;
    unsigned n=std::min(cap,in->total-in->pos);
    for(unsigned i=0;i<n;++i){
        double t=(in->pos+i)/44100.;
        pcm[2*i]=(int32_t)(0.7*2147483647.*std::sin(2*M_PI*440*t));
        pcm[2*i+1]=(int32_t)(0.5*2147483647.*std::sin(2*M_PI*660*t));
    }
    in->pos+=n;
    return n;
}
static int cancel(void *ctx){return ((Input*)ctx)->cancel;}
static void progress(void *,int,unsigned){}
static void no_temp(){
    DIR *d=opendir(".");assert(d);
    struct dirent *entry;
    while((entry=readdir(d)))assert(std::strncmp(entry->d_name,".trainer-",9));
    closedir(d);
}
int main(){
    char name[256];assert(hq_export_path("Music/kuku.mp3",200,75,name,sizeof name)==HQ_OK);
    assert(!std::strcmp(name,"Music/kuku+2x75%.mp3"));
    assert(hq_export_path("Music/.hidden",-200,125,name,sizeof name)==HQ_OK&&!std::strcmp(name,"Music/.hidden-2x125%.mp3"));
    assert(hq_export_path("Music/a.mp3",200,75,name,4)==HQ_INVALID);
    for(int pitch:{-12,12})for(int tempo:{25,400}){
        assert(hq_export_path("Music/kuku.mp3",pitch*100,tempo,name,sizeof name)==HQ_OK);
        char expected[256];std::snprintf(expected,sizeof expected,"Music/kuku%+dx%d%%.mp3",pitch,tempo);
        assert(!std::strcmp(name,expected));
    }
    assert(hq_export_path("Music/kuku.mp3",-1251,100,name,sizeof name)==HQ_INVALID);
    assert(hq_export_path("Music/kuku.mp3",1251,100,name,sizeof name)==HQ_INVALID);
    assert(hq_export_path("Music/kuku.mp3",0,24,name,sizeof name)==HQ_INVALID);
    assert(hq_export_path("Music/kuku.mp3",0,401,name,sizeof name)==HQ_INVALID);
    FILE *source=fopen("kuku.mp3","wb");assert(source);fputs("original",source);fclose(source);
    Input in;assert(hq_export_mp3("kuku.mp3",44100,200,75,read_tone,cancel,progress,&in)==HQ_OK);
    assert(access("kuku+2x75%.mp3",F_OK)==0);no_temp();
    Input repeat;assert(hq_export_mp3("kuku.mp3",44100,200,75,read_tone,cancel,progress,&repeat)==HQ_EXISTS);
    assert(!repeat.pos);
    Input f;f.fail=true;assert(hq_export_mp3("kuku.mp3",44100,-200,100,read_tone,cancel,progress,&f)==HQ_DECODE);
    no_temp();assert(access("kuku-2x100%.mp3",F_OK)!=0);
    Input cancelled;cancelled.cancel=true;assert(hq_export_mp3("kuku.mp3",44100,300,100,read_tone,cancel,progress,&cancelled)==HQ_CANCELLED);
    no_temp();
    source=fopen("kuku.mp3","rb");char content[16]={0};assert(fread(content,1,sizeof content,source)==8);fclose(source);assert(!strcmp(content,"original"));
    Input short_input;short_input.total=111;assert(hq_export_mp3("kuku.mp3",44100,-100,100,read_tone,cancel,progress,&short_input)==HQ_OK);no_temp();
    for(int pitch:{-12,12})for(int tempo:{25,400}){
        Input extreme;
        assert(hq_export_mp3("kuku.mp3",44100,pitch*100,tempo,read_tone,cancel,progress,&extreme)==HQ_OK);
        assert(hq_export_path("kuku.mp3",pitch*100,tempo,name,sizeof name)==HQ_OK);
        assert(access(name,F_OK)==0);no_temp();
    }
    assert(hq_export_path("Music/kuku.mp3",225,75,name,sizeof name)==HQ_OK&&!strcmp(name,"Music/kuku+2.25x75%.mp3"));
    assert(hq_export_path("Music/kuku.mp3",-25,100,name,sizeof name)==HQ_OK&&!strcmp(name,"Music/kuku-0.25x100%.mp3"));
    for(int cents:{225,-25,1250,-1250}){
        int speed=cents==225?75:cents==-25?100:cents>0?400:25;
        Input fine;
        assert(hq_export_mp3("kuku.mp3",44100,cents,speed,read_tone,cancel,progress,&fine)==HQ_OK);
        assert(hq_export_path("kuku.mp3",cents,speed,name,sizeof name)==HQ_OK);
        assert(access(name,F_OK)==0);no_temp();
    }
    puts("HQ MP3: naming, real encoding, duration inputs, no overwrite, cancel, decoder failure and short input passed");
}
