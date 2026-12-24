#include "mic_session.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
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

static void show(MicSession *s,enum MicState state,const char *msg){
    s->state=state;snprintf(s->message,sizeof s->message,"%s",msg);++s->revision;
}
void mic_init(MicSession *s){
    memset(s,0,sizeof *s);s->voice.fd=-1;
}
static bool child_spawn(MicChild *w,const char *exe,const char *a,const char *b){
    int fds[2];
    if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,fds))return false;
    if(fcntl(fds[0],F_SETFL,O_NONBLOCK)<0){close(fds[0]);close(fds[1]);return false;}
    pid_t parent=getpid(),pid=fork();
    if(pid==0){
        setpgid(0,0);
        signal(SIGTERM,SIG_DFL);signal(SIGINT,SIG_DFL);signal(SIGHUP,SIG_DFL);signal(SIGPIPE,SIG_DFL);
        prctl(PR_SET_PDEATHSIG,SIGTERM);
        if(getppid()!=parent)_exit(1);
        int in=open("/dev/null",O_RDONLY|O_CLOEXEC);
        if(in<0||dup2(in,STDIN_FILENO)<0||dup2(fds[1],STDOUT_FILENO)<0)_exit(1);
        execl(exe,exe,a,b,(char *)NULL);_exit(127);
    }
    close(fds[1]);
    if(pid<0){close(fds[0]);return false;}
    setpgid(pid,pid);*w=(MicChild){pid,fds[0]};return true;
}
static void child_stop(MicChild *w){
    if(w->pid<=0){if(w->fd>=0)close(w->fd);*w=(MicChild){0,-1};return;}
    pid_t pid=w->pid;kill(pid,SIGTERM);
    for(int i=0;i<25;++i){
        pid_t r=waitpid(pid,NULL,WNOHANG);
        if(r==pid||(r<0&&errno==ECHILD)){close(w->fd);*w=(MicChild){0,-1};return;}
        usleep(10000);
    }
    kill(-pid,SIGKILL);kill(pid,SIGKILL);
    while(waitpid(pid,NULL,0)<0&&errno==EINTR){}
    close(w->fd);*w=(MicChild){0,-1};
}
static bool valid_address(const char *a){
    if(!a||strlen(a)!=17)return false;
    for(int i=0;i<17;++i)if(i%3==2?a[i]!=':':!isxdigit((unsigned char)a[i]))return false;
    return true;
}
static bool valid_path(const MicSession *s,const char *path){
    if(!valid_address(s->address))return false;
    char dev[18],want[128];
    for(int i=0;i<18;++i)dev[i]=s->address[i]==':'?'_':(char)toupper((unsigned char)s->address[i]);
    for(int i=0;i<2;++i){
        snprintf(want,sizeof want,"/org/bluealsa/hci0/dev_%s/%s/source",dev,i?"hspag":"hfpag");
        if(!strcmp(path,want))return true;
    }
    return false;
}
static void clear_pitch(MicSession *s){
    memset(&s->pitch,0,sizeof s->pitch);tuner_stream_init(&s->stream,s->rate);++s->measurement;
}
static void capture_off(MicSession *s){
    child_stop(&s->voice);
    s->path[0]=0;s->rate=0;clear_pitch(s);
}
void mic_error(MicSession *s,const char *msg){
    capture_off(s);show(s,MIC_ERROR,msg);
}
bool mic_begin(MicSession *s,const char *address){
    capture_off(s);s->address[0]=0;
    if(!valid_address(address)){show(s,MIC_ERROR,"Bluetooth not connected");return false;}
    strcpy(s->address,address);show(s,MIC_CONNECTING,"Opening headset microphone");
    return true;
}
void mic_open_result(MicSession *s,const char *path,unsigned rate,const char *error,uint32_t now){
    if(s->state!=MIC_CONNECTING)return;
    if(error){mic_error(s,error);return;}
    if(!path||!valid_path(s,path)||(rate!=8000&&rate!=16000)){
        mic_error(s,"Unsupported microphone");return;
    }
    strcpy(s->path,path);s->rate=rate;
    show(s,MIC_READY,"Microphone ready");mic_listen(s,now);
}
void mic_listen(MicSession *s,uint32_t now){
    if(s->state!=MIC_READY||!valid_path(s,s->path))return;
    clear_pitch(s);
    if(!child_spawn(&s->voice,MIC_PCM_TOOL,"open",s->path)){mic_error(s,"Mic did not start");return;}
    s->last_sample=now;show(s,MIC_LISTENING,"Listening...");
}
void mic_pause(MicSession *s){
    if(s->state!=MIC_LISTENING)return;
    child_stop(&s->voice);clear_pitch(s);show(s,MIC_READY,"Microphone paused");
}
void mic_close(MicSession *s){
    capture_off(s);s->address[0]=0;show(s,MIC_OFF,"");
}
static void poll_voice(MicSession *s,uint32_t now){
    unsigned char buf[4096];
    for(int i=0;i<8;++i){
        ssize_t n=read(s->voice.fd,buf,sizeof buf);
        if(n<0&&(errno==EINTR||errno==EAGAIN))break;
        if(n<=0){mic_error(s,"Headset mic disconnected");return;}
        s->last_sample=now;tuner_stream_feed(&s->stream,buf,(size_t)n);
    }
    if(tuner_stream_measure(&s->stream,&s->pitch))++s->measurement;
    if(now-s->last_sample>12000u){mic_error(s,"No headset audio");return;}
    if(now-s->last_sample>700u&&s->pitch.hz){clear_pitch(s);}
}
void mic_poll(MicSession *s,uint32_t now){
    if(s->state==MIC_LISTENING)poll_voice(s,now);
}
