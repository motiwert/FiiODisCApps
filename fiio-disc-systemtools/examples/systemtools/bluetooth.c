#include "bluetooth.h"
#include "bt_prefs.h"
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <time.h>
static uint64_t now(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static void status(Bluetooth *b,const char *s){snprintf(b->status,sizeof b->status,"%s",s);++b->revision;}
void bt_init(Bluetooth *b,const char *root,const char *script){
    memset(b,0,sizeof *b);b->fd=-1;b->root=root;b->script=script;b->volume=5;status(b,"Bluetooth off");
}
static void stop(Bluetooth *b,const char *s){
    if(b->pid&&!b->stopping){kill(b->pid,SIGTERM);b->stopping=true;b->busy=true;b->since=now();}
    status(b,s);
}
static bool command(Bluetooth *b,const char *op,const char *address){
    char msg[80];int n=snprintf(msg,sizeof msg,"%s\t%s\t\t\n",op,address?address:"");
    if(!b->pid||b->stopping||send(b->fd,msg,n,MSG_NOSIGNAL)!=n){stop(b,"Bluetooth helper unavailable");return false;}
    b->busy=true;b->since=now();++b->revision;return true;
}
static bool launch(Bluetooth *b){
    if(b->pid)return !b->stopping;
    char path[PATH_MAX];const char *script=b->script;
    const char *filename=b->receiver?"headset.sh":"disc-demo.sh";
    if(!script){
        ssize_t n=readlink("/proc/self/exe",path,sizeof path-1);
        if(n<0||n==(ssize_t)sizeof path-1){status(b,"Cannot locate Bluetooth helper");return false;}
        path[n]=0;char *p=strrchr(path,'/');
        if(!p||sizeof path-(size_t)(p+1-path)<strlen(filename)+1){status(b,"Cannot locate Bluetooth helper");return false;}
        strcpy(p+1,filename);script=path;
    }
    if(access(script,R_OK)){status(b,"Bluetooth helper missing");return false;}
    int sockets[2];
    if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,sockets)<0){status(b,"Cannot open Bluetooth control");return false;}
    if(fcntl(sockets[0],F_SETFL,O_NONBLOCK)<0){close(sockets[0]);close(sockets[1]);return false;}
    pid_t parent=getpid(),pid=fork();
    if(!pid){
        setpgid(0,0);signal(SIGTERM,SIG_DFL);signal(SIGINT,SIG_DFL);
        prctl(PR_SET_PDEATHSIG,SIGTERM);if(getppid()!=parent)_exit(127);
        if(dup2(sockets[1],0)<0||dup2(sockets[1],1)<0)_exit(127);
        execl("/bin/sh","sh",script,b->receiver?"receiver":"bluetooth",(char*)NULL);_exit(127);
    }
    close(sockets[1]);
    if(pid<0){close(sockets[0]);status(b,"Cannot launch Bluetooth helper");return false;}
    setpgid(pid,pid);b->pid=pid;b->fd=sockets[0];b->length=0;b->discard=false;
    b->busy=true;b->stopping=false;b->since=now();b->count=0;
    b->connected[0]=b->profiles[0]=0;
    if(b->receiver){
        b->rate=0;b->format[0]=b->codec[0]=b->sender[0]=b->pcm[0]=0;
        b->mic_pending=b->mic_ready=false;b->mic_error[0]=0;b->diagnostics[0]=0;
        status(b,"Starting receiver...");return command(b,"LISTEN",NULL);
    }
    bt_pref_load(b->root,b->last,&b->volume);
    b->reconnecting=!b->skip_resume&&b->last[0];b->skip_resume=false;
    status(b,b->reconnecting?"Reconnecting...":"Starting Bluetooth...");
    return true;
}
bool bt_start(Bluetooth *b){b->receiver=false;return launch(b);}
bool rx_start(Bluetooth *b){b->receiver=true;return launch(b);}
bool rx_check(Bluetooth *b){
    if(!b->receiver||!b->connected[0]||b->busy||!b->pid)return false;
    b->mic_error[0]=0;b->mic_ready=false;
    if(!command(b,"CHECK",b->connected))return false;
    b->mic_pending=true;status(b,"Checking audio format...");return true;
}
void bt_scan(Bluetooth *b){
    if(b->busy||!b->pid)return;
    if(command(b,"scan",NULL)){b->count=0;status(b,"Searching...");}
}
void bt_connect(Bluetooth *b,unsigned row){
    if(b->busy||row>=b->count)return;
    if(command(b,"connect",b->rows[row].address))status(b,"Connecting...");
}
void bt_disconnect(Bluetooth *b){
    if(!b->busy&&b->connected[0]&&command(b,"disconnect",b->connected)){
        b->forget=true;status(b,"Disconnecting...");
    }
}
void bt_cancel(Bluetooth *b){
    if(!b->reconnecting||b->stopping)return;
    b->reconnecting=false;b->skip_resume=true;b->restart=true;stop(b,"Cancelling...");
}
bool bt_mic(Bluetooth *b){
    if(!b->connected[0]||b->busy)return false;
    b->mic_ready=false;b->mic_error[0]=0;b->pcm[0]=0;b->rate=0;
    if(!command(b,"mic",b->connected))return false;
    b->mic_pending=true;status(b,"Opening headset microphone...");return true;
}
static void row(Bluetooth *b,char *s){
    char *paired=strchr(s,'\t');if(!paired)return;*paired++=0;
    char *name=strchr(paired,'\t');if(!name||!bt_pref_address(s))return;*name++=0;
    unsigned i;for(i=0;i<b->count;i++)if(!strcmp(s,b->rows[i].address))break;
    if(i==BT_ROWS)return;
    if(i==b->count)++b->count;
    strcpy(b->rows[i].address,s);snprintf(b->rows[i].name,sizeof b->rows[i].name,"%s",name);
    b->rows[i].paired=!strcmp(paired,"paired");++b->revision;
}
static void rx_line(Bluetooth *b,const char *tag,char *payload){
    if(!strcmp(tag,"DIAG")){
        size_t n=strlen(b->diagnostics),len=strlen(payload);
        if(n+len+2>sizeof b->diagnostics){
            /* Keep recent evidence without dropping a partial protocol line. */
            size_t drop=n+len+2-sizeof b->diagnostics;
            char *next=strchr(b->diagnostics+drop,'\n');
            if(next){++next;memmove(b->diagnostics,next,strlen(next)+1);}
            else b->diagnostics[0]=0;
            n=strlen(b->diagnostics);
        }
        snprintf(b->diagnostics+n,sizeof b->diagnostics-n,"%s\n",payload);
        return;
    }
    if(!strcmp(tag,"STATUS")){status(b,payload);return;}
    if(!strcmp(tag,"ERROR")){
        b->busy=false;status(b,payload);
        if(b->mic_pending){b->mic_pending=false;b->mic_ready=true;snprintf(b->mic_error,sizeof b->mic_error,"%s",payload);}
        b->connected[0]=0;return;
    }
    if(strcmp(tag,"RECEIVER")||!b->busy)return;
    char *addr=strsep(&payload,"\t"),*path=strsep(&payload,"\t"),*rate=strsep(&payload,"\t"),
         *format=strsep(&payload,"\t"),*codec=strsep(&payload,"\t");
    char expected[128],dev[18];
    bool valid=addr&&path&&rate&&format&&codec&&payload&&!strchr(payload,'\t')&&bt_pref_address(addr);
    unsigned hz=0;
    if(valid){
        for(unsigned i=0;i<18;i++)dev[i]=addr[i]==':'?'_':toupper((unsigned char)addr[i]);
        snprintf(expected,sizeof expected,"/org/bluealsa/hci0/dev_%s/a2dpsnk/source",dev);
        valid=!strcmp(expected,path)&&(!b->mic_pending||!strcmp(addr,b->connected))&&
            *rate&&strlen(rate)<=6&&strspn(rate,"0123456789")==strlen(rate)&&
            (!strcmp(format,"S16_LE")||!strcmp(format,"S24_3LE")||!strcmp(format,"S24_LE")||!strcmp(format,"S32_LE"))&&
            strlen(codec)<sizeof b->codec&&strspn(codec,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._+-")==strlen(codec);
        if(valid){hz=(unsigned)atoi(rate);valid=hz>=8000&&hz<=192000;}
    }
    b->busy=false;
    if(valid){
        strcpy(b->connected,addr);strcpy(b->pcm,path);b->rate=hz;
        strcpy(b->format,format);strcpy(b->codec,*codec?codec:"A2DP");
        snprintf(b->sender,sizeof b->sender,"%s",payload);status(b,"Sender connected");
    }else {
        b->connected[0]=0;status(b,"Invalid stereo PCM");
        strcpy(b->mic_error,"Invalid stereo PCM");
    }
    if(b->mic_pending){b->mic_pending=false;b->mic_ready=true;}
}
static void line(Bluetooth *b){
    char *s=strchr(b->line,'\t');if(!s||b->stopping)return;*s++=0;
    if(b->receiver){rx_line(b,b->line,s);return;}
    if(!strcmp(b->line,"READY")){
        b->busy=false;
        if(b->reconnecting){if(!command(b,"resume",b->last)){b->restart=b->skip_resume=true;}}
        else bt_scan(b);
    }else if(!strcmp(b->line,"ROW"))row(b,s);
    else if(!strcmp(b->line,"STATUS"))status(b,s);
    else if(!strcmp(b->line,"LINK")){
        if(*s&&!bt_pref_address(s))return;
        strcpy(b->connected,s);if(*s)b->profiles[0]=0;
        if(*s){strcpy(b->last,s);bt_pref_save(b->root,s,b->volume);}
        else if(b->forget){b->last[0]=0;bt_pref_save(b->root,NULL,0);}
        b->forget=false;++b->revision;
    }else if(!strcmp(b->line,"PROFILE")){
        size_t n=strlen(b->profiles);if(n<sizeof b->profiles-1)
            snprintf(b->profiles+n,sizeof b->profiles-n,"%s\n",s);
    }else if(!strcmp(b->line,"MIC")){
        char *rate=strchr(s,'\t');if(!rate||!b->mic_pending)return;*rate++=0;
        char dev[18];for(unsigned i=0;i<18;i++)dev[i]=b->connected[i]==':'?'_':toupper((unsigned char)b->connected[i]);
        char hfp[128],hsp[128];
        snprintf(hfp,sizeof hfp,"/org/bluealsa/hci0/dev_%s/hfpag/source",dev);
        snprintf(hsp,sizeof hsp,"/org/bluealsa/hci0/dev_%s/hspag/source",dev);
        if((!strcmp(rate,"8000")||!strcmp(rate,"16000"))&&(!strcmp(s,hfp)||!strcmp(s,hsp))){
            strcpy(b->pcm,s);b->rate=(unsigned)atoi(rate);
        }else snprintf(b->mic_error,sizeof b->mic_error,"Unsupported microphone PCM");
    }else if(!strcmp(b->line,"MIC_ERROR"))snprintf(b->mic_error,sizeof b->mic_error,"%s",s);
    else if(!strcmp(b->line,"DONE")){
        b->busy=false;b->forget=false;
        if(b->mic_pending){b->mic_pending=false;b->mic_ready=true;if(!b->rate&&!b->mic_error[0])strcpy(b->mic_error,"No microphone response");}
        if(b->reconnecting){b->reconnecting=false;if(!b->connected[0])bt_scan(b);}
        ++b->revision;
    }
}
void bt_poll(Bluetooth *b){
    if(!b->pid)return;
    char buf[1024];ssize_t n;
    for(unsigned k=0;k<16&&(n=recv(b->fd,buf,sizeof buf,0))>0;k++)
        for(ssize_t i=0;i<n;i++){
            if(buf[i]=='\n'){b->line[b->length]=0;if(!b->discard)line(b);b->length=0;b->discard=false;}
            else if(buf[i]&&b->length<sizeof b->line-1)b->line[b->length++]=buf[i];
            else b->discard=true;
        }
    uint64_t elapsed=now()-b->since;
    if(b->stopping&&elapsed>=5000)kill(-b->pid,SIGKILL);
    else if(b->busy&&!b->stopping&&elapsed>=(b->receiver?(b->mic_pending?75000:240000):65000)){
        if(b->reconnecting){b->reconnecting=false;b->restart=b->skip_resume=true;}
        stop(b,"Bluetooth operation timed out");
    }
    pid_t finished=waitpid(b->pid,NULL,WNOHANG);
    if(!finished||(finished<0&&errno==EINTR))return;
    bool linked=b->connected[0]!=0,was_reconnecting=b->reconnecting,was_stopping=b->stopping;
    if(was_reconnecting&&!was_stopping){b->restart=b->skip_resume=true;}
    close(b->fd);b->fd=-1;b->pid=0;b->busy=b->stopping=b->reconnecting=false;
    b->connected[0]=0;
    if(b->mic_pending){b->mic_pending=false;b->mic_ready=true;b->rate=0;strcpy(b->mic_error,"Bluetooth helper stopped");}
    ++b->revision;
    if(b->restart){b->restart=false;launch(b);}
    else if((linked&&!was_stopping)||!b->status[0]||!strcmp(b->status,"Starting receiver...")||!strcmp(b->status,"Starting Bluetooth...")||!strcmp(b->status,"Reconnecting..."))
        status(b,"Bluetooth helper stopped");
}
void bt_shutdown(Bluetooth *b){
    b->restart=false;b->reconnecting=false;b->mic_pending=b->mic_ready=false;
    if(b->pid)stop(b,"Bluetooth off");
}
void bt_close(Bluetooth *b){
    bt_shutdown(b);
    while(b->pid){bt_poll(b);usleep(10000);}
}
