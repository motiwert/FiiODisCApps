#ifndef RECORDER_SESSION_H
#define RECORDER_SESSION_H
// UI thread owns both child processes. Neither discovery nor waiting for
// a Bluetooth packet should prevent a Stop tap from being processed.
#include "record.h"
#include "bt_prefs.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef CARD_ROOT
#define CARD_ROOT "/tmp/sdcard"
#endif
#ifndef RADIO_SCRIPT
#define RADIO_SCRIPT "./headset.sh"
#endif
#ifndef PCM_TOOL
#define PCM_TOOL "/usr/bin/bluealsa-cli"
#endif

enum screen {HOME, FINDING, DEVICES, PAIRING, RECONNECTING, RECONNECT_DEVICE, READY, RECORDING, SAVED, PLAYING, CONFIRM_DELETE, PROBLEM,
              SEARCH_OLD, OLDER, CONVERTING, COPIED, RX_WAIT, RX_CHECK};
static enum screen state;
static bool redraw;
static char message[112], pcm_path[128], pcm_codec[24];
static bool receiver_mode;
static unsigned pcm_rate;
static capture_format pcm_format;
typedef struct { char addr[18], name[112]; bool known; } headset;
static headset devices[32], selected;
static int total, page;
typedef struct { pid_t pid; int fd; } worker;
static worker radio={0,-1}, voice={0,-1};
static uint32_t operation_at, last_sample;
static recording clip = {.dir=-1, .fd=-1};
static char line[512];
static size_t used;
static bool overflow;

static void show(enum screen next, const char *text) {
    // Failed playback reconnection leaves the saved memo available for review.
    if ((state==RECONNECTING || (state==RX_CHECK&&clip.sealed)) && next==PROBLEM) next=SAVED;
    state = next;
    snprintf(message, sizeof message, "%s", text);
    redraw = true;
}

static bool spawn_child(worker *w, const char *path, const char *a, const char *b, bool duplex) {
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM|SOCK_CLOEXEC, 0, fds)) return false;
    if (fcntl(fds[0], F_SETFL, O_NONBLOCK) == -1) {
        close(fds[0]); close(fds[1]); return false;
    }
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0,0);
        signal(SIGTERM,SIG_DFL); signal(SIGINT,SIG_DFL); signal(SIGHUP,SIG_DFL);
        signal(SIGPIPE,SIG_DFL);
        prctl(PR_SET_PDEATHSIG,SIGTERM);
        if (getppid() != parent) _exit(1);
        int input = duplex ? fds[1] : open("/dev/null", O_RDONLY|O_CLOEXEC);
        if (dup2(input, STDIN_FILENO)<0 || dup2(fds[1], STDOUT_FILENO)<0) _exit(1);
        execl(path, path, a, b, (char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    if (pid < 0) { close(fds[0]); return false; }
    setpgid(pid,pid);
    w->pid=pid; w->fd=fds[0];
    return true;
}

static void stop_child(worker *w) {
    if (w->pid <= 0) return;
    pid_t pid=w->pid;
    // Keep the control channel open until the helper has run its EXIT
    // trap. Otherwise a status write during cancellation can raise SIGPIPE.
    kill(pid, SIGTERM);
    // Give the helper time to release its own BlueZ, BlueALSA and UART.
    for (int i=0; i<(w==&radio ? 120 : 25); i++) {
        pid_t result = waitpid(pid, NULL, WNOHANG);
        if (result == pid || (result < 0 && errno == ECHILD)) {
            close(w->fd);
            *w=(worker){0,-1};
            return;
        }
        usleep(10000);
    }
    kill(-pid, SIGKILL);
    kill(pid, SIGKILL);
    while (waitpid(pid,NULL,0)<0 && errno==EINTR) {}
    close(w->fd);
    *w=(worker){0,-1};
}

static void radio_off(void) {
    stop_child(&radio);
    used=0; overflow=false; pcm_path[0]=0;
}

static bool address_ok(const char *addr) {
    if (strlen(addr)!=17) return false;
    for (int i=0; i<17; i++)
        if (i%3==2 ? addr[i]!=':' : !isxdigit((unsigned char)addr[i])) return false;
    return true;
}
static bool is_microphone(const char *path) {
    if (!address_ok(selected.addr)) return false;
    char dev[18], wanted[100];
    for (int i=0; i<18; i++) dev[i]=selected.addr[i]==':'?'_':selected.addr[i];
    for (int i=0; i<2; i++) {
        snprintf(wanted,sizeof wanted,"/org/bluealsa/hci0/dev_%s/%s/source",
                 dev, i ? "hspag" : "hfpag");
        if (!strcmp(path,wanted)) return true;
    }
    return false;
}

static bool receiver_path(const char *path,const char *addr){
    if(!address_ok(addr))return false;
    char dev[18],wanted[128];
    for(int i=0;i<18;++i)dev[i]=addr[i]==':'?'_':(char)toupper((unsigned char)addr[i]);
    snprintf(wanted,sizeof wanted,"/org/bluealsa/hci0/dev_%s/a2dpsnk/source",dev);
    return !strcmp(wanted,path);
}
static bool send_request(const char *command) {
    operation_at=monotonic_ms();
    ssize_t n=send(radio.fd,command,strlen(command),MSG_NOSIGNAL);
    if (n==(ssize_t)strlen(command)) return true;
    radio_off(); show(PROBLEM,"Bluetooth stopped"); return false;
}
static void scan(void) {
    if (receiver_mode) radio_off();
    receiver_mode=false;
    record_release(&clip);
    page=total=0; pcm_path[0]=0;
    bool fresh = !radio.pid;
    if (fresh && !spawn_child(&radio,"/bin/sh",RADIO_SCRIPT,NULL,true)) {
        show(PROBLEM,"Radio unavailable"); return;
    }
    if (send_request("SCAN\n")) show(FINDING, fresh ? "Starting Bluetooth" : "Searching for headsets");
}
// Recorder's initial headset connection shares the playback preference.
static void start_headset(void){
    char address[18];int level=4;
    if(!bt_pref_load(CARD_ROOT,address,&level)){scan();return;}
    radio_off();receiver_mode=false;
    record_release(&clip);
    page=total=0;
    memset(&selected,0,sizeof selected);
    strcpy(selected.addr,address);strcpy(selected.name,"Last headset");selected.known=true;
    if(!spawn_child(&radio,"/bin/sh",RADIO_SCRIPT,NULL,true)){
        show(PROBLEM,"Radio unavailable");return;
    }
    char request[40];snprintf(request,sizeof request,"RESUME\t%s\n",address);
    show(RECONNECT_DEVICE,"Reconnecting");
    send_request(request);
}
static void cancel_headset_reconnect(void){
    radio_off();scan();
}
static void receive_audio(void){
    record_release(&clip);
    radio_off();receiver_mode=true;
    memset(&selected,0,sizeof selected);pcm_codec[0]=0;pcm_rate=0;pcm_format=PCM_VOICE;
    if(!spawn_child(&radio,"/bin/sh",RADIO_SCRIPT,"receiver",true)){
        show(PROBLEM,"Radio unavailable");return;
    }
    if(send_request("LISTEN\n"))show(RX_WAIT,"Starting Bluetooth");
}
static void connect_selected(enum screen next) {
    char request[40];
    snprintf(request,sizeof request,"CONNECT\t%s\n",selected.addr);
    show(next,next==PAIRING ? "Connecting" : "Reconnecting");
    send_request(request);
}
static void choose(int index) {
    if (state!=DEVICES || index<0 || index>=total) return;
    selected=devices[index];
    connect_selected(PAIRING);
}

static void device_name(headset *h,const char *row) {
    // Do not feed broken UTF-8 or control characters into the screen renderer.
    size_t len=0;
    for (const unsigned char *p=(const unsigned char *)row; *p; ) {
        int chars=(*p<0x80)?1:(*p>=0xc2 && *p<0xe0)?2:
                  (*p>=0xe0 && *p<0xf0)?3:(*p>=0xf0 && *p<=0xf4)?4:0;
        if (!chars || len+chars>=sizeof h->name || *p<32 || *p==127) break;
        for (int j=1; j<chars; j++) if ((p[j]&0xc0)!=0x80) {chars=0; break;}
        if (!chars || (*p==0xe0 && p[1]<0xa0) || (*p==0xed && p[1]>=0xa0) ||
            (*p==0xf0 && p[1]<0x90) || (*p==0xf4 && p[1]>=0x90)) break;
        memcpy(h->name+len,p,chars); len+=chars; p+=chars;
    }
    h->name[len]=0;
    if (!len) strcpy(h->name,h->addr);
}
static void device_row(char *row) {
    char *addr=strsep(&row,"\t"), *pair=strsep(&row,"\t");
    if (!addr || !pair || !row || total==32 || !address_ok(addr)) return;
    for (int i=0;i<total;i++) if (!strcmp(devices[i].addr,addr)) return;
    headset *h=&devices[total++];memcpy(h->addr,addr,18);
    h->known=!strcmp(pair,"paired");device_name(h,row);
}
static void play_memo(void);
static void open_capture(void);
static bool parse_receiver(char *s){
    char *addr=strsep(&s,"\t"),*path=strsep(&s,"\t"),*rate=strsep(&s,"\t"),
        *format=strsep(&s,"\t"),*codec=strsep(&s,"\t");
    if(!addr||!path||!rate||!format||!codec||!s||strchr(s,'\t')||!receiver_path(path,addr))return false;
    if(state==RX_CHECK&&strcmp(addr,selected.addr))return false;
    if(!*rate||strlen(rate)>6||strspn(rate,"0123456789")!=strlen(rate))return false;
    unsigned hz=(unsigned)atoi(rate);
    if(hz<8000||hz>192000)return false;
    capture_format f=!strcmp(format,"S16_LE")?PCM_S16:!strcmp(format,"S24_3LE")?PCM_S24_PACKED:
        !strcmp(format,"S24_LE")?PCM_S24_PADDED:!strcmp(format,"S32_LE")?PCM_S32:PCM_VOICE;
    if(f==PCM_VOICE||strlen(codec)>=sizeof pcm_codec||
       strspn(codec,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._+-")!=strlen(codec))return false;
    strcpy(selected.addr,addr);device_name(&selected,s);selected.known=true;
    strcpy(pcm_path,path);pcm_rate=hz;pcm_format=f;strcpy(pcm_codec,*codec?codec:"A2DP");
    return true;
}
static void handle_line(char *s) {
    char *tag=strsep(&s,"\t");
    bool connecting=state==PAIRING || state==RECONNECTING || state==RECONNECT_DEVICE;
    bool receiving=state==RX_WAIT||state==RX_CHECK;
    if (!s || (!connecting && state!=FINDING&&!receiving)) return;
    if (!strcmp(tag,"STATUS")) show(state,s);
    else if (!strcmp(tag,"ERROR")) {
        if(state==RECONNECT_DEVICE){scan();return;}
        if(receiving)pcm_path[0]=0;
        show(PROBLEM,s);
    }
    else if(receiving&&!strcmp(tag,"RECEIVER")){
        if(!receiver_mode||!parse_receiver(s)){pcm_path[0]=0;show(PROBLEM,"Invalid stereo PCM");return;}
        if(state==RX_CHECK)open_capture();
        else show(READY,"");
    }
    else if (state==FINDING && !strcmp(tag,"DEVICE")) device_row(s);
    else if (state==FINDING && !strcmp(tag,"LIST")) {
        if (total) show(DEVICES,"");
        else show(PROBLEM,"No headsets found");
    } else if (connecting && !strcmp(tag,"MIC")) {
        if (!is_microphone(s)) { if(state==RECONNECT_DEVICE)scan();else show(PROBLEM,"Wrong microphone"); return; }
        strcpy(pcm_path,s);
        if(state!=RECONNECTING){
            char old[18];int level=4;
            bt_pref_load(CARD_ROOT,old,&level);
            bt_pref_save(CARD_ROOT,selected.addr,level);
        }
        if (state==RECONNECTING) play_memo();
        else show(READY,"");
    }
}
static void feed(const char *data, size_t n) {
    for (size_t i=0; i<n; i++) {
        if (data[i]=='\n') {
            line[used]=0;
            if (!overflow) handle_line(line);
            used=0; overflow=false;
        } else if (used+1>=sizeof line || !data[i]) overflow=true;
        else line[used++]=data[i];
    }
}

static const char *storage_message(int err) {
    if (err==ENOSPC) return "Card nearly full";
    if (err==EFBIG) return "WAV size limit";
    if (err==EROFS || err==EACCES) return "Card is read-only";
    return "Check microSD card";
}
#include "preview.h"
#include "older.h"

static void delete_memo(void) {
    if (state!=CONFIRM_DELETE) return;
    int error=record_delete(&clip);
    if (error) { show(SAVED,error==ESTALE?"File changed":"Cannot delete file");return; }
    if (radio.pid && *pcm_path) show(READY,"Memo deleted");
    else show(HOME,"Memo deleted");
}

static void start_recording(void) {
    if ((state!=READY && state!=SAVED) || !radio.pid) return;
    if(receiver_mode){
        if(!receiver_path(pcm_path,selected.addr))return;
        char request[40];snprintf(request,sizeof request,"CHECK\t%s\n",selected.addr);
        show(RX_CHECK,"Checking audio format");send_request(request);return;
    }
    if(is_microphone(pcm_path))open_capture();
}
static void open_capture(void) {
    record_release(&clip);
    int err=receiver_mode?record_prepare_native(&clip,CARD_ROOT,pcm_rate,pcm_format):record_prepare(&clip,CARD_ROOT);
    if (err) { show(PROBLEM,storage_message(err)); return; }
    if (!spawn_child(&voice,PCM_TOOL,"open",pcm_path,false)) {
        record_finish(&clip); show(PROBLEM,receiver_mode?"Audio did not start":"Mic did not start"); return;
    }
    last_sample=monotonic_ms();
    show(RECORDING,"");
}
static void finish(const char *why) {
    if (state!=RECORDING) return;
    stop_child(&voice);
    int error=record_seal(&clip);
    if (error || !clip.bytes) record_release(&clip);
    if (error) { show(PROBLEM,"Save failed. Check card."); return; }
    if (!clip.bytes) {
        show(PROBLEM,why ? why : "No audio captured");
        return;
    }
    snprintf(review_note,sizeof review_note,"%s",why ? why : clip.maximum<16 ? "Very low signal" : "");
    show(SAVED,review_note);
}
static void drain_audio(uint32_t now) {
    unsigned char buffer[4096];
    for (int i=0; i<16; i++) {
        ssize_t size=read(voice.fd,buffer,sizeof buffer);
        if (size<0 && (errno==EAGAIN || errno==EINTR)) break;
        if (size<=0) {
            finish(clip.received ? (receiver_mode?"Source disconnected":"Mic disconnected") : (receiver_mode?"Audio did not open":"Mic did not open"));
            pcm_path[0]=0; return;
        }
        last_sample=now;
        int error=record_append(&clip,buffer,(size_t)size);
        if (error) { finish(storage_message(error)); pcm_path[0]=0; return; }
    }
    if (now-last_sample >= (clip.received ? 5000u : receiver_mode?30000u:12000u)) {
        finish(clip.received ? (receiver_mode?"Source stalled":"Mic stalled") : (receiver_mode?"No Bluetooth audio":"No headset audio")); pcm_path[0]=0;
    }
}
static void poll_session(uint32_t now) {
    if (state==RECORDING) drain_audio(now);
    if (state==PLAYING) poll_preview(now);
    if (state==SEARCH_OLD) find_old();
    if (state==CONVERTING) copy_chunk();
    if (!radio.pid) return;
    char data[2048];
    ssize_t n=read(radio.fd,data,sizeof data);
    if (n>0) feed(data,(size_t)n);
    else if (n==0 || (errno!=EAGAIN && errno!=EINTR)) {
        if(state==RECONNECT_DEVICE){cancel_headset_reconnect();return;}
        if (state==RECORDING) finish("Bluetooth stopped");
        if (state==PLAYING && !record_native(&clip)) end_preview("Bluetooth stopped");
        if (state!=SAVED && state!=CONFIRM_DELETE && state!=PROBLEM && !(state==PLAYING&&record_native(&clip))) show(PROBLEM,"Bluetooth stopped");
        radio_off();
        if (state==SAVED) redraw=true;
    }
    if(state==RECONNECT_DEVICE&&now-operation_at>75000u){cancel_headset_reconnect();return;}
    if ((state==RX_WAIT&&now-operation_at>240000u) || ((state==FINDING || state==PAIRING || state==RECONNECTING || state==RX_CHECK) && now-operation_at>75000u)) {
        radio_off(); show(PROBLEM,"Bluetooth timed out");
    }
}
#endif
