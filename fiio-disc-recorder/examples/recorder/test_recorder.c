#define main device_main
static char card[]="card-XXXXXX";
#define CARD_ROOT card
#define RADIO_SCRIPT "./mock-radio.sh"
#define PCM_TOOL "./mock-pcm"
#include "main.c"
#undef main
#include <assert.h>
#include <math.h>
#include <sys/stat.h>

#define ADDRESS "12:34:56:78:90:AB"
#define MIC "/org/bluealsa/hci0/dev_12_34_56_78_90_AB/hfpag/source"
#define HSP "/org/bluealsa/hci0/dev_12_34_56_78_90_AB/hspag/source"
#define RX "/org/bluealsa/hci0/dev_12_34_56_78_90_AB/a2dpsnk/source"
static void flush(lv_disp_drv_t *d,const lv_area_t *r,lv_color_t *p) {
    (void)r; (void)p;
    lv_disp_flush_ready(d);
}
static void snap(const char *name) {
    lv_obj_invalidate(lv_scr_act()); lv_refr_now(NULL);
    FILE *f=fopen(name,"wb"); assert(f);
    fprintf(f,"P6\n360 360\n255\n");
    for(int i=0;i<360*360;i++){
        int x=i%360-180,y=i/360-180;
        lv_color_t c=x*x+y*y<32400?pixels[i]:lv_color_hex(0x000000);
        fputc(c.ch.red,f);fputc(c.ch.green,f);fputc(c.ch.blue,f);
    }
    assert(!fclose(f));
}
static lv_point_t touch;
static bool down;
static void simulate(lv_indev_drv_t *drv,lv_indev_data_t *data) {
    (void)drv;
    data->point=touch;
    data->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;check_exit_swipe(drv,data);
}
static void advance(void) {
    for(int n=0;n<8;n++) {lv_tick_inc(10);lv_timer_handler();}
}
static void tap(int x,int y) {
    touch=(lv_point_t){x,y};
    down=true;advance();down=false;advance();
    if (redraw) draw();
}
static void swipe_vertical(bool up){
    touch=(lv_point_t){180,up?280:80};down=true;advance();
    for(int i=1;i<=5;++i){touch.y=up?280-40*i:80+40*i;advance();}
    down=false;advance();for(int i=0;i<9;++i)advance();
    if(redraw)draw();
}
static void swipe_right(void){
    touch=(lv_point_t){75,180};down=true;advance();
    for(int i=1;i<=4;++i){touch.x=75+45*i;advance();}
    down=false;advance();for(int i=0;i<3;i++)advance();if(redraw)draw();
}
static void swipe_more(void){swipe_vertical(true);assert(state==HOME&&swipe_position(rec_deck)==1);}
static void wait_state(enum screen what) {
    uint32_t start=monotonic_ms();
    while (state!=what && monotonic_ms()-start<3000) {
        poll_session(monotonic_ms());
        usleep(1000);
    }
    if (state!=what) fprintf(stderr,"Unexpected state %d (%s), wanted %d\n",state,message,what);
    assert(state==what);
    if(redraw) draw();
}
static void script(const char *path, const char *body) {
    FILE *f=fopen(path,"w");assert(f);
    assert(fputs("#!/bin/sh\n",f)>=0 && fputs(body,f)>=0);
    assert(!fclose(f) && !chmod(path,0700));
}
static uint32_t u32(const unsigned char *b) {
    return b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);
}
static void check_wav(const char *name,uint32_t bytes) {
    char file[256];
    snprintf(file,sizeof file,"%s/Recordings/%s",card,name);
    FILE *f=fopen(file,"rb");assert(f);
    unsigned char h[44];assert(fread(h,1,44,f)==44);
    assert(!memcmp(h,"RIFF",4) && u32(h+4)==36+bytes);
    assert(!memcmp(h+8,"WAVEfmt ",8) && u32(h+16)==16);
    assert(u32(h+20)==0x20001 && u32(h+24)==48000 && u32(h+28)==192000);
    assert(u32(h+32)==0x100004 && !memcmp(h+36,"data",4) && u32(h+40)==bytes);
    assert(!fseek(f,0,SEEK_END) && ftell(f)==44+(long)bytes);
    assert(!fclose(f));
}
int wired_preview_file(const recording *r,int progress_fd){
    unsigned char data[4096];uint32_t sent=0;
    FILE *out=fopen("wired.raw","wb");if(!out)return EIO;
    while(sent<r->bytes){
        size_t n=r->bytes-sent;if(n>sizeof data)n=sizeof data;
        if(pread(r->fd,data,n,(off_t)44+sent)!=(ssize_t)n||fwrite(data,1,n,out)!=n){fclose(out);return EIO;}
        sent+=n;
    }
    fclose(out);
    return send(progress_fd,&sent,sizeof sent,MSG_NOSIGNAL)==sizeof sent?0:EIO;
}
static void check_native(const recording *r,unsigned rate,unsigned bits,unsigned frames,const unsigned char *expected){
    assert(!record_check(r));
    unsigned bytes=frames*2*(bits/8);
    unsigned char h[44];
    assert(pread(r->fd,h,44,0)==44&&!memcmp(h,"RIFF",4)&&u32(h+4)==bytes+36);
    assert(!memcmp(h+8,"WAVEfmt ",8)&&u32(h+16)==16&&u32(h+20)==0x20001);
    assert(u32(h+24)==rate&&u32(h+28)==rate*2*bits/8&&u32(h+32)==((bits<<16)|2*(bits/8)));
    assert(!memcmp(h+36,"data",4)&&u32(h+40)==bytes&&r->received==frames&&r->bytes==bytes);
    unsigned char block[4096];
    for(unsigned off=0;off<bytes;){
        unsigned n=bytes-off;if(n>sizeof block)n=sizeof block;
        assert(pread(r->fd,block,n,44+off)==n&&!memcmp(block,expected+off,n));off+=n;
    }
}
static void native_tests(void){
    static unsigned char src[4096*8],want[4096*8];
    recording r;
    const capture_format formats[]={PCM_S16,PCM_S24_PACKED,PCM_S24_PADDED,PCM_S32};
    const unsigned rates[]={44100,48000,96000,192000};
    for(unsigned f=0;f<4;++f)for(unsigned k=0;k<4;++k){
        assert(!record_prepare_native(&r,card,rates[k],formats[f]));
        unsigned in=r.input_bytes,out=r.sample_bytes,frames=4096;
        for(unsigned i=0;i<frames*2;++i)for(unsigned b=0;b<in;++b)
            src[i*in+b]=(unsigned char)(17*i+53*b+(i%2?83:0));
        for(unsigned i=0;i<frames*2;++i)memcpy(want+i*out,src+i*in,out);
        unsigned n=frames*2*in;
        for(unsigned off=0;off<n;){
            unsigned take=1+off%19;if(take>n-off)take=n-off;
            assert(!record_append(&r,src+off,take));off+=take;
        }
        assert(!record_append(&r,src,1)); /* discard incomplete final frame */
        assert(r.native_pending==1&&r.peak>30000&&!strncmp(r.name,"BT-",3));
        assert(!record_seal(&r));check_native(&r,rates[k],out*8,frames,want);
        assert(!record_delete(&r));
    }
    assert(record_prepare_native(&r,card,0,PCM_S16)==EINVAL);
    assert(record_prepare_native(&r,card,48000,PCM_VOICE)==EINVAL);
    assert(!record_prepare_native(&r,card,48000,PCM_S32));
    assert(!record_append(&r,src,7)&&r.fd<0);
    assert(!record_finish(&r)&&!r.bytes);
    assert(!record_prepare_native(&r,card,48000,PCM_S16));
    assert(record_append(&r,src,UINT32_MAX)==EFBIG);
    record_abort(&r);
    puts("Recorder: 16 native stereo format/rate combinations, exact PCM, partial frames, PCM size and invalid formats passed");
}
static void storage_tests(void) {
    recording r;
    char dir[180];
    snprintf(dir,sizeof dir,"%s/Recordings",card);
    assert(!symlink(".",dir));
    assert(record_prepare(&r,card)!=0 && r.dir==-1);
    assert(!unlink(dir));
    assert(!record_prepare(&r,card));
    unsigned char fragment[]={0,128,1,0,2,0,3};
    assert(!record_append(&r,fragment,1) && r.fd<0);
    assert(!record_append(&r,fragment+1,6) && r.peak==32768 && r.received==3);
    unsigned char silent[1000]={0};
    for(int i=0;i<80;i++) assert(!record_append(&r,silent,sizeof silent));
    assert(!record_append(&r,silent,32));
    check_wav(r.name,40003*GROUP);
    assert(!record_finish(&r));
    char a[48];strcpy(a,r.name);
    assert(!record_prepare(&r,card) && !record_append(&r,silent,2));
    assert(strcmp(a,r.name));
    assert(record_append(&r,silent,MAX_AUDIO)==EFBIG);
    assert(!record_finish(&r));check_wav(a,40019*GROUP);check_wav(r.name,GROUP);
    assert(!record_prepare(&r,card) && !record_append(&r,silent,100));
    assert(!record_seal(&r) && !record_check(&r));
    assert(!renameat(r.dir,r.name,r.dir,"moved.wav"));
    int other=openat(r.dir,r.name,O_CREAT|O_EXCL|O_WRONLY,0600);
    assert(other>=0 && !close(other));
    assert(record_delete(&r)==ESTALE && !faccessat(r.dir,r.name,F_OK,0));
    record_release(&r);
    assert(!record_prepare(&r,card) && !record_append(&r,silent,100));
    assert(!record_seal(&r) && !ftruncate(r.fd,44));
    assert(record_delete(&r)==ESTALE && !faccessat(r.dir,r.name,F_OK,0));
    record_release(&r);
    assert(!record_prepare(&r,card)); assert(!record_finish(&r) && !*r.name);
    assert(record_append(&r,silent,2)==EBADF);
    assert(!record_prepare(&r,card));
    r.fd=open("/dev/full",O_WRONLY);
    assert(r.fd>=0 && record_append(&r,silent,sizeof silent)==ENOSPC);
    record_finish(&r);
}
static void parser_tests(void) {
    show(FINDING,"");
    const char *rows="DEVICE\tbad\tnew\tBad\nDEVICE\t" ADDRESS "\tpaired\tStudio\n"
                     "DEVICE\t" ADDRESS "\tnew\tDuplicate\nLIST\t\n";
    for(const char *p=rows;*p;p++) feed(p,1);
    assert(state==DEVICES && total==1 && devices[0].known);
    selected=devices[0];
    assert(is_microphone(MIC) && is_microphone(HSP));
    assert(!is_microphone("/org/bluealsa/hci0/dev_12_34_56_78_90_AB/hfpag/sink"));
    assert(!is_microphone("/org/bluealsa/hci0/dev_12_34_56_78_90_AB/a2dpsnk/source"));
    assert(!is_microphone("/org/bluealsa/hci0/dev_12_34_56_78_90_AA/hfpag/source"));
    assert(!is_microphone(MIC ";test"));
    char big[800];memset(big,'a',sizeof big);feed(big,sizeof big);feed("\n",1);
    show(PAIRING,"");feed("MIC\tinvalid\n",12);assert(state==PROBLEM);
}
// A stationary test signal of known duration and frequency detects wrong
// sample rates, input misalignment, swapped byte order and stereo packing.
static int16_t sample_at(unsigned frame, unsigned rate) {
    return (int16_t)lround(7000*sin(2*acos(-1.)*440*frame/rate));
}
static void verify_signal(const char *name) {
    check_wav(name,192000);
    char path[256];
    snprintf(path,sizeof path,"%s/Recordings/%s",card,name);
    FILE *f=fopen(path,"rb");assert(f && !fseek(f,44,SEEK_SET));
    int prev=0, up=0;
    for(int i=0;i<48000;i++) {
        int16_t frame[2];
        assert(fread(frame,2,2,f)==2 && frame[0]==frame[1]);
        if (!(i%6)) assert(frame[0]==sample_at(i/6,8000));
        if (i>=96 && i<48000-96) assert(abs(frame[0]-sample_at(i,48000))<=5);
        if (prev<=0 && frame[0]>0) up++;
        prev=frame[0];
    }
    assert(up==440 && fgetc(f)==EOF && !fclose(f));
}
static void old_tests(void) {
    char original[200], copy[200];
    snprintf(original,sizeof original,"%s/Recordings/REC-20260101-010101.wav",card);
    snprintf(copy,sizeof copy,"%s/Recordings/REC-20260101-010101-48k.wav",card);
    unsigned char v1[44+16000]={0};
    memcpy(v1,"RIFF",4);memcpy(v1+8,"WAVEfmt ",8);memcpy(v1+36,"data",4);
    v1[4]=0xa4;v1[5]=0x3e;v1[16]=16;v1[20]=v1[22]=1;
    v1[24]=0x40;v1[25]=0x1f;v1[28]=v1[40]=0x80;v1[29]=v1[41]=0x3e;
    v1[32]=2;v1[34]=16;
    FILE *f=fopen("tone.raw","rb");assert(f && fread(v1+44,1,16000,f)==16000 && !fclose(f));
    f=fopen(original,"wb");assert(f && fwrite(v1,1,sizeof v1,f)==sizeof v1 && !fclose(f));
    assert(old_name("REC-voice-002.wav") && !old_name("REC-20260101-010101-48k.wav"));
    assert(!old_name("REC-20260101-0101.wav") && !old_name("voice.wav"));
    swipe_more();tap(180,139);wait_state(OLDER);assert(old.input>=0);snap("old.ppm");
    tap(180,246);assert(state==CONVERTING);poll_session(monotonic_ms());
    assert(old.done==4096 && !access(copy,F_OK));progress_update();snap("converting.ppm");
    tap(180,287);assert(state==HOME && access(copy,F_OK) && !access(original,F_OK));
    swipe_more();tap(180,139);wait_state(OLDER);assert(old.input>=0);
    f=fopen(copy,"wb");assert(f && fputc(42,f)==42 && !fclose(f));
    tap(180,246);assert(state==OLDER && strstr(message,"exists"));
    f=fopen(copy,"rb");assert(f && fgetc(f)==42 && !fclose(f) && !unlink(copy));
    tap(180,246);wait_state(COPIED);snap("copied.ppm");
    verify_signal("REC-20260101-010101-48k.wav");
    f=fopen(original,"rb");assert(f);
    for(size_t i=0;i<sizeof v1;i++) assert(fgetc(f)==v1[i]);
    assert(fgetc(f)==EOF && !fclose(f));
    tap(180,301);assert(state==HOME);
    swipe_more();tap(180,139);wait_state(OLDER);assert(old.input<0);
    tap(180,267);assert(state==HOME);
}
static void receiver_gui_tests(void){
    static unsigned char stereo[48000*4];
    for(unsigned i=0;i<48000;++i){
        int16_t l=sample_at(i,48000),r=sample_at(i*2,48000);
        stereo[4*i]=(uint16_t)l;stereo[4*i+1]=(uint16_t)l>>8;
        stereo[4*i+2]=(uint16_t)r;stereo[4*i+3]=(uint16_t)r>>8;
    }
    FILE *f=fopen("stereo.raw","wb");assert(f&&fwrite(stereo,1,sizeof stereo,f)==sizeof stereo&&!fclose(f));
    script(RADIO_SCRIPT,
        "[ \"$1\" = receiver ] || exit 1\n"
        "read cmd; [ \"$cmd\" = LISTEN ] || exit 2\n"
        "printf 'STATUS\\tConnect to DISC from sender\\n'\n"
        "printf 'RECEIVER\\t" ADDRESS "\\t" RX "\\t44100\\tS16_LE\\tSBC\\tPhone\\n'\n"
        "while read cmd addr; do [ \"$cmd $addr\" = 'CHECK " ADDRESS "' ] || exit 3; "
        "printf 'RECEIVER\\t" ADDRESS "\\t" RX "\\t48000\\tS16_LE\\tAAC\\tPhone\\n'; done\n");
    script(PCM_TOOL,"[ \"$1 $2\" = 'open " RX "' ] || exit 1\ncat stereo.raw\nexec sleep 10\n");
    show(HOME,"");draw();tap(180,218);assert(state==RX_WAIT);snap("receiver-wait.ppm");
    wait_state(READY);assert(receiver_mode&&pcm_rate==44100&&!strcmp(pcm_codec,"SBC")&&!voice.pid);
    snap("receiver-ready.ppm");tap(180,254);assert(state==RX_CHECK&&!voice.pid);
    wait_state(RECORDING);assert(record_native(&clip)&&clip.rate==48000&&!strcmp(pcm_codec,"AAC"));
    for(unsigned i=0;i<1000&&clip.received<48000;++i){poll_session(monotonic_ms());usleep(1000);}
    assert(clip.received==48000);live_update(last_paint+90);snap("receiver-recording.ppm");
    tap(180,284);assert(state==SAVED&&clip.sealed&&!voice.pid);
    check_native(&clip,48000,16,48000,stereo);snap("receiver-saved.ppm");
    tap(110,202);assert(state==PLAYING&&preview.wired);wait_state(SAVED);assert(!*message&&!speaker.pid);
    f=fopen("wired.raw","rb");assert(f);
    for(unsigned i=0;i<sizeof stereo;++i)assert(fgetc(f)==stereo[i]);
    assert(fgetc(f)==EOF&&!fclose(f));
    /* Second native take verifies the format again and preserves the old file. */
    char first[48];strcpy(first,clip.name);
    tap(180,258);assert(state==RX_CHECK);wait_state(RECORDING);
    for(unsigned i=0;i<1000&&clip.received<48000;++i){poll_session(monotonic_ms());usleep(1000);}
    tap(180,284);assert(state==SAVED&&strcmp(first,clip.name)&&!faccessat(clip.dir,first,F_OK,0));
    tap(250,202);assert(state==CONFIRM_DELETE);tap(116,265);assert(state==READY);
    tap(180,313);assert(state==HOME&&!radio.pid);
    /* Reject wrong device/profile/rate/format without opening PCM. */
    receiver_mode=true;show(RX_WAIT,"");
    const char *bad[]={
        "RECEIVER\t" ADDRESS "\t" MIC "\t48000\tS16_LE\tSBC\tPhone\n",
        "RECEIVER\t" ADDRESS "\t" RX "\t48000junk\tS16_LE\tSBC\tPhone\n",
        "RECEIVER\t" ADDRESS "\t" RX "\t48000\tS16_BE\tSBC\tPhone\n",
        "RECEIVER\t" ADDRESS "\t" RX "\t48000\tS16_LE\tSBC\tExtra\tBad\n"};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;++i){show(RX_WAIT,"");feed(bad[i],strlen(bad[i]));assert(state==PROBLEM&&!voice.pid);}
    puts("Recorder: incoming receiver, changed negotiated format, native WAV, wired replay, another take and parser rejection passed");
}
static void gui_tests(void) {
    script(RADIO_SCRIPT,
        "read cmd; [ \"$cmd\" = SCAN ] || exit 2\n"
        "printf 'DEVICE\\t" ADDRESS "\\tpaired\\tStudio Buds\\n"
        "DEVICE\\t22:33:44:55:66:77\\tnew\\tTravel Headset\\n"
        "DEVICE\\t33:44:55:66:77:88\\tnew\\tMore\\nLIST\\t\\n'\n"
        "read cmd device; [ \"$cmd $device\" = 'CONNECT " ADDRESS "' ] || exit 3\n"
        "printf 'MIC\\t" MIC "\\n'\nread cmd\n");
    script(PCM_TOOL,"if [ \"$1 $2\" = 'open /org/bluealsa/hci0/dev_12_34_56_78_90_AB/hfpag/sink' ]; then exec cat >replay.raw; fi\n"
                    "[ \"$1 $2\" = 'open " MIC "' ] || exit 1\n"
                    "cat tone.raw\nexec sleep 10\n");
    FILE *tone=fopen("tone.raw","wb"); assert(tone);
    for(int i=0;i<MIC_RATE;i++) {
        int16_t v=sample_at(i,8000);
        assert(fwrite(&v,2,1,tone)==1);
    }
    fclose(tone);
    build_ui();snap("home.ppm"); assert(state==HOME);
    old_tests();
    tap(180,139);wait_state(DEVICES);snap("devices.ppm");
    assert(!voice.pid && total==3);swipe_vertical(true);assert(state==DEVICES&&page==1);
    swipe_vertical(false);assert(state==DEVICES&&page==0);tap(180,110);wait_state(READY);
    assert(!voice.pid && !strcmp(pcm_path,MIC));snap("ready.ppm");
    tap(180,254);assert(state==RECORDING && voice.pid);
    swipe_right();assert(!done&&state==RECORDING&&lv_obj_get_x(lv_scr_act())==0);
    for(int i=0;i<1000 && clip.received<8000;i++) {usleep(2000);poll_session(monotonic_ms());}
    assert(clip.received==8000 && clip.maximum>6900);
    for(int i=0;i<BARS;i++) {
        clip.peak=(i%8==0)?2:(i*1197)%3200;
        live_update(last_paint+90);
    }
    snap("recording.ppm");tap(180,284);
    assert(state==SAVED && !voice.pid && clip.fd>=0 && clip.sealed);
    verify_signal(clip.name);snap("saved.ppm");
    tap(110,202);assert(state==PLAYING && speaker.pid);
    poll_session(monotonic_ms());progress_update();snap("playing.ppm");
    wait_state(SAVED);assert(!speaker.pid && !*message);
    FILE *out=fopen("replay.raw","rb");assert(out);
    for (int i=0;i<8000;i++) {
        int16_t v;
        assert(fread(&v,2,1,out)==1 && v==sample_at(i,8000));
    }
    assert(fgetc(out)==EOF && !fclose(out));
    tap(110,202);assert(state==PLAYING);
    tap(180,287);assert(state==SAVED && !speaker.pid);
    tap(250,202);assert(state==CONFIRM_DELETE);snap("delete.ppm");
    tap(244,265);assert(state==SAVED && !record_check(&clip));
    char keep[48];strcpy(keep,clip.name);
    script(PCM_TOOL,"cat tone.raw\n");
    tap(180,258);wait_state(SAVED);assert(strstr(message,"disconnected"));
    verify_signal(clip.name);assert(!*pcm_path);
    char just_saved[256];snprintf(just_saved,sizeof just_saved,"%s/Recordings/%s",card,clip.name);
    tap(110,202);assert(state==RECONNECTING);
    tap(180,287);assert(state==SAVED && !radio.pid && !record_check(&clip));
    script(RADIO_SCRIPT,
        "read cmd device; [ \"$cmd $device\" = 'CONNECT " ADDRESS "' ] || exit 3\n"
        "printf 'MIC\\t" MIC "\\n'\nread cmd\n");
    script(PCM_TOOL,"exec cat >replay.raw\n");
    tap(110,202);wait_state(PLAYING);wait_state(SAVED);
    assert(!strcmp(pcm_path,MIC) && !record_check(&clip));
    script(PCM_TOOL,"exit 1\n");
    tap(110,202);wait_state(SAVED);assert(*message && !record_check(&clip));
    tap(250,202);assert(state==CONFIRM_DELETE && !access(just_saved,F_OK));
    tap(116,265);assert(state==HOME && access(just_saved,F_OK) && errno==ENOENT);
    verify_signal(keep);
    strcpy(pcm_path,MIC);
    script(PCM_TOOL,"exec sleep 10\n");
    show(READY,"");start_recording();drain_audio(last_sample+12000);
    assert(state==PROBLEM && !clip.bytes && !voice.pid);
    show(READY,"");strcpy(pcm_path,MIC);start_recording();
    assert(!record_append(&clip,(unsigned char[]){5,6},2));
    drain_audio(last_sample+5000);assert(state==SAVED);check_wav(clip.name,GROUP);
    record_release(&clip);
    radio_off();assert(!radio.pid && radio.fd==-1);
}
static void resume_tests(void){
    char last[18];int level=4;
    assert(bt_pref_load(card,last,&level)&&!strcmp(last,ADDRESS));
    script(RADIO_SCRIPT,
        "read cmd device; [ \"$cmd $device\" = 'RESUME " ADDRESS "' ] || exit 3\n"
        "printf 'MIC\\t" MIC "\\n'\nread cmd\n");
    show(HOME,"");draw();tap(180,139);wait_state(READY);
    assert(!strcmp(pcm_path,MIC));radio_off();
    script(RADIO_SCRIPT,
        "read cmd device; [ \"$cmd $device\" = 'RESUME " ADDRESS "' ] || exit 3\n"
        "printf 'ERROR\\tNot connected\\n'\nread cmd; [ \"$cmd\" = SCAN ] || exit 2\n"
        "printf 'DEVICE\\t" ADDRESS "\\tpaired\\tStudio Buds\\nLIST\\t\\n'\nread cmd\n");
    show(HOME,"");draw();tap(180,139);wait_state(DEVICES);assert(total==1);radio_off();
    script(RADIO_SCRIPT,
        "read cmd device; case \"$cmd\" in RESUME) read ignored ;; SCAN) "
        "printf 'DEVICE\\t" ADDRESS "\\tpaired\\tStudio Buds\\nLIST\\t\\n' ;; esac\nread cmd\n");
    show(HOME,"");draw();tap(180,139);assert(state==RECONNECT_DEVICE);
    snap("recorder-reconnect.ppm");tap(180,287);wait_state(DEVICES);
    assert(total==1&&bt_pref_load(card,last,&level)&&!strcmp(last,ADDRESS));
    radio_off();
    puts("Recorder shared headset preference, resume success, failure fallback and cancellation passed");
}
int main(void) {
    assert(mkdtemp(card));
    char apps[128];snprintf(apps,sizeof apps,"%s/apps",card);assert(!mkdir(apps,0700));
    storage_tests();native_tests();parser_tests();
    lv_init();
    lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
    lv_disp_drv_t d;lv_disp_drv_init(&d);
    d.draw_buf=&buf;d.hor_res=d.ver_res=360;d.flush_cb=flush;d.full_refresh=1;
    lv_disp_t *screen=lv_disp_drv_register(&d);assert(screen);
    lv_indev_drv_t in;lv_indev_drv_init(&in);
    in.type=LV_INDEV_TYPE_POINTER;in.read_cb=simulate;
    lv_indev_t *input=lv_indev_drv_register(&in);assert(input);
    gui_tests();resume_tests();receiver_gui_tests();
    show(HOME,"");draw();touch=(lv_point_t){75,180};down=true;advance();
    touch.x=125;advance();assert(!done&&lv_obj_get_x(lv_scr_act())==50);
    down=false;advance();for(int i=0;i<3;i++)advance();
    assert(!done&&lv_obj_get_x(lv_scr_act())==0);
    swipe_right();assert(done&&state==HOME&&lv_obj_get_x(lv_scr_act())==360);
    lv_indev_delete(input);lv_disp_remove(screen);lv_mem_free(d.draw_ctx);
    puts("Recorder: simulated touch, headset selection, pitch, replay, deletion, conversion and failure tests passed");
    return 0;
}
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c) { (void)a; (void)b; (void)c; return true; }
