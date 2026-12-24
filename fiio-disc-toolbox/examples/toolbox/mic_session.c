#include "mic_session.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef MIC_PCM_TOOL
#define MIC_PCM_TOOL "/usr/bin/bluealsa-cli"
#endif
#ifndef MIC_HELPER
#define MIC_HELPER "headset.sh"
#endif

static void show(MicSession *s,enum MicState state,const char *msg){
    s->state=state;snprintf(s->message,sizeof s->message,"%s",msg);++s->revision;
}
void mic_init(MicSession *s){
    memset(s,0,sizeof *s);s->radio.fd=s->voice.fd=-1;
}
static bool child_spawn(MicChild *w,const char *exe,const char *a,const char *b,bool duplex){
    int fds[2];
    if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,fds))return false;
    if(fcntl(fds[0],F_SETFL,O_NONBLOCK)<0){close(fds[0]);close(fds[1]);return false;}
    pid_t parent=getpid(),pid=fork();
    if(pid==0){
        setpgid(0,0);
        signal(SIGTERM,SIG_DFL);signal(SIGINT,SIG_DFL);signal(SIGHUP,SIG_DFL);signal(SIGPIPE,SIG_DFL);
        prctl(PR_SET_PDEATHSIG,SIGTERM);
        if(getppid()!=parent)_exit(1);
        int in=duplex?fds[1]:open("/dev/null",O_RDONLY|O_CLOEXEC);
        if(in<0||dup2(in,STDIN_FILENO)<0||dup2(fds[1],STDOUT_FILENO)<0)_exit(1);
        execl(exe,exe,a,b,(char *)NULL);_exit(127);
    }
    close(fds[1]);
    if(pid<0){close(fds[0]);return false;}
    setpgid(pid,pid);*w=(MicChild){pid,fds[0]};return true;
}
static void child_stop(MicChild *w,bool helper){
    if(w->pid<=0){if(w->fd>=0)close(w->fd);*w=(MicChild){0,-1};return;}
    pid_t pid=w->pid;kill(pid,SIGTERM);
    for(int i=0;i<(helper?150:25);++i){
        pid_t r=waitpid(pid,NULL,WNOHANG);
        if(r==pid||(r<0&&errno==ECHILD)){close(w->fd);*w=(MicChild){0,-1};return;}
        usleep(10000);
    }
    kill(-pid,SIGKILL);kill(pid,SIGKILL);
    while(waitpid(pid,NULL,0)<0&&errno==EINTR){}
    close(w->fd);*w=(MicChild){0,-1};
}
static bool helper_path(char *path,size_t size){
    ssize_t n=readlink("/proc/self/exe",path,size-1);
    if(n<=0||(size_t)n>=size-1)return false;
    path[n]=0;char *slash=strrchr(path,'/');
    if(!slash||(size_t)(slash+1-path)+sizeof MIC_HELPER>size)return false;
    memcpy(slash+1,MIC_HELPER,sizeof MIC_HELPER);return access(path,R_OK)==0;
}
static bool valid_address(const char *a){
    if(strlen(a)!=17)return false;
    for(int i=0;i<17;++i)if(i%3==2?a[i]!=':':!isxdigit((unsigned char)a[i]))return false;
    return true;
}
static bool valid_path(const MicSession *s,const char *path){
    if(!valid_address(s->selected.addr))return false;
    char dev[18],want[128];
    for(int i=0;i<18;++i)dev[i]=s->selected.addr[i]==':'?'_':s->selected.addr[i];
    for(int i=0;i<2;++i){
        snprintf(want,sizeof want,"/org/bluealsa/hci0/dev_%s/%s/source",dev,i?"hspag":"hfpag");
        if(!strcmp(path,want))return true;
    }
    return false;
}
static void clear_pitch(MicSession *s){
    memset(&s->pitch,0,sizeof s->pitch);tuner_stream_init(&s->stream,s->rate);++s->measurement;
}
static void radio_off(MicSession *s){
    child_stop(&s->voice,false);child_stop(&s->radio,true);
    s->used=0;s->overflow=false;s->path[0]=0;s->rate=0;clear_pitch(s);
}
static void fail(MicSession *s,const char *msg){
    radio_off(s);show(s,MIC_ERROR,msg);
}
static bool request(MicSession *s,const char *text,uint32_t now){
    s->operation_at=now;
    ssize_t n=send(s->radio.fd,text,strlen(text),MSG_NOSIGNAL);
    if(n==(ssize_t)strlen(text))return true;
    fail(s,"Bluetooth stopped");return false;
}
void mic_scan(MicSession *s,uint32_t now){
    if(s->state==MIC_SCANNING||s->state==MIC_CONNECTING)return;
    child_stop(&s->voice,false);s->total=0;s->path[0]=0;s->rate=0;clear_pitch(s);
    if(!s->radio.pid){
        char script[PATH_MAX];
        if(!helper_path(script,sizeof script)||!child_spawn(&s->radio,"/bin/sh",script,NULL,true)){
            show(s,MIC_ERROR,"Mic helper unavailable");return;
        }
    }
    if(request(s,"SCAN\n",now))show(s,MIC_SCANNING,"Searching for headsets");
}
void mic_choose(MicSession *s,unsigned index,uint32_t now){
    if(s->state!=MIC_DEVICES||index>=s->total)return;
    s->selected=s->devices[index];char cmd[40];
    snprintf(cmd,sizeof cmd,"CONNECT\t%s\n",s->selected.addr);
    if(request(s,cmd,now))show(s,MIC_CONNECTING,"Connecting headset");
}
void mic_listen(MicSession *s,uint32_t now){
    if(s->state!=MIC_READY||!s->radio.pid||!valid_path(s,s->path))return;
    clear_pitch(s);
    if(!child_spawn(&s->voice,MIC_PCM_TOOL,"open",s->path,false)){fail(s,"Mic did not start");return;}
    s->last_sample=now;show(s,MIC_LISTENING,"Listening...");
}
void mic_pause(MicSession *s){
    if(s->state!=MIC_LISTENING)return;
    child_stop(&s->voice,false);clear_pitch(s);show(s,MIC_READY,"Microphone paused");
}
void mic_close(MicSession *s){
    radio_off(s);show(s,MIC_OFF,"");
}
static void device_row(MicSession *s,char *row){
    char *a=strsep(&row,"\t"),*pair=strsep(&row,"\t");
    if(!a||!pair||!row||s->total>=32||!valid_address(a))return;
    for(unsigned i=0;i<s->total;++i)if(!strcmp(a,s->devices[i].addr))return;
    MicDevice *d=&s->devices[s->total++];strcpy(d->addr,a);d->known=!strcmp(pair,"paired");
    /* Sanitize the display name rather than handing malformed UTF-8 to LVGL. */
    size_t len=0;
    for(const unsigned char *p=(const unsigned char *)row;*p;){
        unsigned chars=*p<0x80?1:*p>=0xc2&&*p<0xe0?2:*p>=0xe0&&*p<0xf0?3:*p>=0xf0&&*p<=0xf4?4:0;
        if(!chars||len+chars>=sizeof d->name||*p<32||*p==127)break;
        for(unsigned j=1;j<chars;++j)if((p[j]&0xc0)!=0x80){chars=0;break;}
        if(!chars||(*p==0xe0&&p[1]<0xa0)||(*p==0xed&&p[1]>=0xa0)||(*p==0xf0&&p[1]<0x90)||(*p==0xf4&&p[1]>=0x90))break;
        memcpy(d->name+len,p,chars);len+=chars;p+=chars;
    }
    d->name[len]=0;if(!len)strcpy(d->name,a);
}
static void handle_line(MicSession *s,char *line,uint32_t now){
    char *tag=strsep(&line,"\t");
    if(!line)return;
    bool connecting=s->state==MIC_CONNECTING,scanning=s->state==MIC_SCANNING;
    if(!connecting&&!scanning)return;
    if(!strcmp(tag,"STATUS"))show(s,s->state,line);
    else if(!strcmp(tag,"ERROR"))show(s,MIC_ERROR,line);
    else if(scanning&&!strcmp(tag,"DEVICE"))device_row(s,line);
    else if(scanning&&!strcmp(tag,"LIST"))show(s,s->total?MIC_DEVICES:MIC_ERROR,s->total?"Choose headset":"No headsets found");
    else if(connecting&&!strcmp(tag,"MIC")){
        char *path=strsep(&line,"\t");
        if(!line||!valid_path(s,path)||(strcmp(line,"8000")&&strcmp(line,"16000"))){
            show(s,MIC_ERROR,"Unsupported microphone");return;
        }
        strcpy(s->path,path);s->rate=(unsigned)atoi(line);
        show(s,MIC_READY,"Microphone ready");mic_listen(s,now);
    }
}
void mic_feed(MicSession *s,const char *data,size_t n,uint32_t now){
    for(size_t i=0;i<n;++i){
        if(data[i]=='\n'){
            s->line[s->used]=0;
            if(!s->overflow)handle_line(s,s->line,now);
            s->used=0;s->overflow=false;
        }else if(!data[i]||s->used+1>=sizeof s->line)s->overflow=true;
        else s->line[s->used++]=data[i];
    }
}
static void poll_voice(MicSession *s,uint32_t now){
    unsigned char buf[4096];
    for(int i=0;i<8;++i){
        ssize_t n=read(s->voice.fd,buf,sizeof buf);
        if(n<0&&(errno==EINTR||errno==EAGAIN))break;
        if(n<=0){fail(s,"Headset mic disconnected");return;}
        s->last_sample=now;tuner_stream_feed(&s->stream,buf,(size_t)n);
    }
    if(tuner_stream_measure(&s->stream,&s->pitch))++s->measurement;
    if(now-s->last_sample>12000u){fail(s,"No headset audio");return;}
    if(now-s->last_sample>700u&&s->pitch.hz){clear_pitch(s);}
}
void mic_poll(MicSession *s,uint32_t now){
    if(s->state==MIC_LISTENING)poll_voice(s,now);
    if(!s->radio.pid)return;
    char buf[2048];ssize_t n=read(s->radio.fd,buf,sizeof buf);
    if(n>0)mic_feed(s,buf,(size_t)n,now);
    else if(n==0||(errno!=EAGAIN&&errno!=EINTR)){if(s->state==MIC_ERROR)radio_off(s);else fail(s,"Bluetooth stopped");return;}
    if((s->state==MIC_SCANNING||s->state==MIC_CONNECTING)&&now-s->operation_at>75000u)fail(s,"Bluetooth timed out");
}
