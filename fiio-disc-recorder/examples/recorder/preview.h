#ifndef RECORDER_PREVIEW_H
#define RECORDER_PREVIEW_H
#include "wired_preview.h"
// The HFP/HSP speaker on this headset consumes the original 8 kHz S16_LE.
// Each 24-byte group starts with one exact microphone sample.
static worker speaker={0,-1};
static struct {
    unsigned char buffer[640];
    size_t used, pos;
    uint32_t sent, start, progress;
    bool eof, wired;
    unsigned char progress_bytes[4];
    unsigned progress_used;
} preview;
static char review_note[112];

static void end_preview(const char *reason) {
    stop_child(&speaker);
    if (reason&&!preview.wired) pcm_path[0]=0;
    show(SAVED,reason ? reason : review_note);
}

static bool spawn_wired_preview(void){
    int pair[2];
    if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair))return false;
    if(fcntl(pair[0],F_SETFL,O_NONBLOCK)<0){close(pair[0]);close(pair[1]);return false;}
    pid_t parent=getpid(),pid=fork();
    if(pid==0){
        close(pair[0]);
        if(radio.fd>=0)close(radio.fd);
        setpgid(0,0);prctl(PR_SET_PDEATHSIG,SIGTERM);
        signal(SIGTERM,SIG_DFL);signal(SIGINT,SIG_DFL);signal(SIGHUP,SIG_DFL);
        if(getppid()!=parent)_exit(1);
        int result=wired_preview_file(&clip,pair[1]);
        close(pair[1]);_exit(result?1:0);
    }
    close(pair[1]);if(pid<0){close(pair[0]);return false;}
    setpgid(pid,pid);speaker=(worker){pid,pair[0]};return true;
}
static void play_memo(void) {
    if (state!=SAVED && state!=RECONNECTING) return;
    if (record_check(&clip)) { show(SAVED,"File changed"); return; }
    if(record_native(&clip)){
        if(!spawn_wired_preview()){show(SAVED,"Wired playback unavailable");return;}
        memset(&preview,0,sizeof preview);preview.wired=true;
        preview.start=preview.progress=monotonic_ms();show(PLAYING,"");return;
    }
    if (!is_microphone(pcm_path) || !radio.pid) {
        if (!address_ok(selected.addr)) { show(SAVED,"Headset unavailable"); return; }
        if (!radio.pid && !spawn_child(&radio,"/bin/sh",RADIO_SCRIPT,NULL,true)) {
            show(SAVED,"Radio unavailable"); return;
        }
        connect_selected(RECONNECTING);
        return;
    }
    char sink[sizeof pcm_path];
    strcpy(sink,pcm_path);
    strcpy(strrchr(sink,'/')+1,"sink");
    if (!spawn_child(&speaker,PCM_TOOL,"open",sink,true)) {
        show(SAVED,"Playback unavailable"); return;
    }
    memset(&preview,0,sizeof preview);
    preview.start=preview.progress=monotonic_ms();
    show(PLAYING,"");
}

static void poll_wired(uint32_t now){
    int status=0;pid_t result=waitpid(speaker.pid,&status,WNOHANG);
    bool exited=result>0||(result<0&&errno==ECHILD);
    for(int i=0;exited||i<64;++i){
        ssize_t n=recv(speaker.fd,preview.progress_bytes+preview.progress_used,4-preview.progress_used,0);
        if(n<0&&errno==EINTR)continue;
        if(n<0&&errno==EAGAIN)break;
        if(n<=0)break;
        preview.progress_used+=(unsigned)n;
        if(preview.progress_used==4){
            uint32_t sent;memcpy(&sent,preview.progress_bytes,4);preview.progress_used=0;
            if(sent>=preview.sent&&sent<=clip.bytes&&sent%record_frame_bytes(&clip)==0){
                preview.sent=sent;preview.progress=now;
            }
        }
    }
    if(exited){
        close(speaker.fd);speaker=(worker){0,-1};
        end_preview(result>0&&WIFEXITED(status)&&!WEXITSTATUS(status)&&preview.sent==clip.bytes?NULL:"Wired playback failed");
        return;
    }
    if(now-preview.progress>8000)end_preview("Playback timed out");
}
static void poll_preview(uint32_t now) {
    if(preview.wired){poll_wired(now);return;}
    int status=0;
    pid_t result=waitpid(speaker.pid,&status,WNOHANG);
    if (result>0 || (result<0 && errno==ECHILD)) {
        close(speaker.fd);
        speaker=(worker){0,-1};
        bool success=result>0 && preview.eof && WIFEXITED(status) && !WEXITSTATUS(status);
        end_preview(success?NULL:"Playback unavailable");
        return;
    }
    if (now-preview.progress>8000) { end_preview("Playback timed out"); return; }
    if (preview.eof) return;
    uint32_t total=clip.bytes/GROUP*2;
    // Bound queued audio and allow the Stop button to interrupt a slow sink.
    uint64_t allowed=((uint64_t)(now-preview.start)+120)*(MIC_RATE*2)/1000;
    if (preview.sent>=allowed) return;
    if (preview.pos==preview.used) {
        unsigned char wav[(sizeof preview.buffer/2)*GROUP];
        size_t n=total-preview.sent;
        if (n>sizeof preview.buffer) n=sizeof preview.buffer;
        size_t want=n/2*GROUP;
        off_t offset=(off_t)44+(off_t)(preview.sent/2)*GROUP;
        ssize_t got=pread(clip.fd,wav,want,offset);
        if (got<0 && errno==EINTR) return;
        if (got!=(ssize_t)want) { end_preview("Cannot read memo"); return; }
        for (size_t i=0;i<n/2;i++) {
            preview.buffer[2*i]=wav[i*GROUP];
            preview.buffer[2*i+1]=wav[i*GROUP+1];
        }
        preview.used=n; preview.pos=0;
    }
    ssize_t n=send(speaker.fd,preview.buffer+preview.pos,
                   preview.used-preview.pos,MSG_NOSIGNAL);
    if (n<0 && (errno==EAGAIN || errno==EINTR)) return;
    if (n<=0) { end_preview("Headset disconnected"); return; }
    preview.pos+=n;
    preview.sent+=n;
    preview.progress=now;
    if (preview.sent==total) {
        // EOF tells bluealsa-cli to drain the voice connection before returning.
        shutdown(speaker.fd,SHUT_WR);
        preview.eof=true;
    }
}
#endif
