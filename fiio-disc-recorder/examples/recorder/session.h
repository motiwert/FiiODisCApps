#ifndef RECORDER_SESSION_H
#define RECORDER_SESSION_H
// UI thread owns both child processes. Neither discovery nor waiting for
// a Bluetooth packet should prevent a Stop tap from being processed.
#include "record.h"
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

enum screen {HOME, FINDING, DEVICES, PAIRING, RECONNECTING, READY, RECORDING, SAVED, PLAYING, CONFIRM_DELETE, PROBLEM,
              SEARCH_OLD, OLDER, CONVERTING, COPIED};
static enum screen state;
static bool redraw;
static char message[112], pcm_path[128];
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
    if (state==RECONNECTING && next==PROBLEM) next=SAVED;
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

static bool send_request(const char *command) {
    operation_at=monotonic_ms();
    ssize_t n=send(radio.fd,command,strlen(command),MSG_NOSIGNAL);
    if (n==(ssize_t)strlen(command)) return true;
    radio_off(); show(PROBLEM,"Bluetooth stopped"); return false;
}
static void scan(void) {
    record_release(&clip);
    page=total=0; pcm_path[0]=0;
    bool fresh = !radio.pid;
    if (fresh && !spawn_child(&radio,"/bin/sh",RADIO_SCRIPT,NULL,true)) {
        show(PROBLEM,"Radio unavailable"); return;
    }
    if (send_request("SCAN\n")) show(FINDING, fresh ? "Starting Bluetooth" : "Searching for headsets");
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

static void device_row(char *row) {
    char *addr=strsep(&row,"\t"), *pair=strsep(&row,"\t");
    if (!addr || !pair || !row || total==32 || !address_ok(addr)) return;
    for (int i=0; i<total; i++) if (!strcmp(devices[i].addr,addr)) return;
    headset *h=&devices[total++];
    memcpy(h->addr,addr,18);
    h->known=!strcmp(pair,"paired");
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
    if (!len) strcpy(h->name,addr);
}
static void play_memo(void);
static void handle_line(char *s) {
    char *tag=strsep(&s,"\t");
    bool connecting=state==PAIRING || state==RECONNECTING;
    if (!s || (!connecting && state!=FINDING)) return;
    if (!strcmp(tag,"STATUS")) show(state,s);
    else if (!strcmp(tag,"ERROR")) show(PROBLEM,s);
    else if (state==FINDING && !strcmp(tag,"DEVICE")) device_row(s);
    else if (state==FINDING && !strcmp(tag,"LIST")) {
        if (total) show(DEVICES,"");
        else show(PROBLEM,"No headsets found");
    } else if (connecting && !strcmp(tag,"MIC")) {
        if (!is_microphone(s)) { show(PROBLEM,"Wrong microphone"); return; }
        strcpy(pcm_path,s);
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
    if ((state!=READY && state!=SAVED) || !radio.pid || !is_microphone(pcm_path)) return;
    record_release(&clip);
    int err=record_prepare(&clip,CARD_ROOT);
    if (err) { show(PROBLEM,storage_message(err)); return; }
    if (!spawn_child(&voice,PCM_TOOL,"open",pcm_path,false)) {
        record_finish(&clip); show(PROBLEM,"Mic did not start"); return;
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
            finish(clip.received ? "Mic disconnected" : "Mic did not open");
            pcm_path[0]=0; return;
        }
        last_sample=now;
        int error=record_append(&clip,buffer,(size_t)size);
        if (error) { finish(storage_message(error)); pcm_path[0]=0; return; }
    }
    if (now-last_sample >= (clip.received ? 5000u : 12000u)) {
        finish(clip.received ? "Mic stalled" : "No headset audio"); pcm_path[0]=0;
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
        if (state==RECORDING) finish("Bluetooth stopped");
        if (state==PLAYING) end_preview("Bluetooth stopped");
        if (state!=SAVED && state!=CONFIRM_DELETE && state!=PROBLEM) show(PROBLEM,"Bluetooth stopped");
        radio_off();
        if (state==SAVED) redraw=true;
    }
    if ((state==FINDING || state==PAIRING || state==RECONNECTING) && now-operation_at>75000u) {
        radio_off(); show(PROBLEM,"Bluetooth timed out");
    }
}
#endif
