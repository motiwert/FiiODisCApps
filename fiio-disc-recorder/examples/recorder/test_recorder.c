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
    data->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
static void advance(void) {
    for(int n=0;n<8;n++) {lv_tick_inc(10);lv_timer_handler();}
}
static void tap(int x,int y) {
    touch=(lv_point_t){x,y};
    down=true;advance();down=false;advance();
    if (redraw) draw();
}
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
    assert(u32(h+20)==0x10001 && u32(h+24)==8000 && u32(h+28)==16000);
    assert(u32(h+32)==0x100002 && !memcmp(h+36,"data",4) && u32(h+40)==bytes);
    assert(!fseek(f,0,SEEK_END) && ftell(f)==44+(long)bytes);
    assert(!fclose(f));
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
    assert(!record_append(&r,fragment+1,6) && r.peak==32768 && r.bytes==6);
    unsigned char silent[1000]={0};
    for(int i=0;i<80;i++) assert(!record_append(&r,silent,sizeof silent));
    check_wav(r.name,80006);
    assert(!record_finish(&r));
    char a[48];strcpy(a,r.name);
    assert(!record_prepare(&r,card) && !record_append(&r,silent,2));
    assert(strcmp(a,r.name));
    assert(record_append(&r,silent,MAX_AUDIO)==EFBIG);
    assert(!record_finish(&r));check_wav(a,80006);check_wav(r.name,2);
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
static void gui_tests(void) {
    script(RADIO_SCRIPT,
        "read cmd; [ \"$cmd\" = SCAN ] || exit 2\n"
        "printf 'DEVICE\\t" ADDRESS "\\tpaired\\tStudio Buds\\n"
        "DEVICE\\t22:33:44:55:66:77\\tnew\\tTravel Headset\\n"
        "DEVICE\\t33:44:55:66:77:88\\tnew\\tMore\\nLIST\\t\\n'\n"
        "read cmd device; [ \"$cmd $device\" = 'CONNECT " ADDRESS "' ] || exit 3\n"
        "printf 'MIC\\t" MIC "\\n'\nread cmd\n");
    script(PCM_TOOL,"[ \"$1 $2\" = 'open " MIC "' ] || exit 1\n"
                    "cat tone.raw\nexec sleep 10\n");
    FILE *tone=fopen("tone.raw","wb"); assert(tone);
    for(int i=0;i<RATE;i++) {
        int16_t v=(int16_t)(7000*sin(i*0.35));
        assert(fwrite(&v,2,1,tone)==1);
    }
    fclose(tone);
    build_ui();snap("home.ppm"); assert(state==HOME);
    tap(180,259);wait_state(DEVICES);snap("devices.ppm");
    assert(!voice.pid && total==3);tap(269,248);assert(page==1);
    tap(91,248);assert(page==0);tap(180,110);wait_state(READY);
    assert(!voice.pid && !strcmp(pcm_path,MIC));snap("ready.ppm");
    tap(180,254);assert(state==RECORDING && voice.pid);
    for(int i=0;i<1000 && clip.bytes<16000;i++) {usleep(2000);poll_session(monotonic_ms());}
    assert(clip.bytes==16000 && clip.maximum>6900);
    for(int i=0;i<BARS;i++) {
        clip.peak=(i%8==0)?2:(i*1197)%3200;
        live_update(last_paint+90);
    }
    snap("recording.ppm");tap(180,284);
    assert(state==SAVED && !voice.pid && clip.fd==-1);
    check_wav(clip.name,16000);snap("saved.ppm");
    script(PCM_TOOL,"cat tone.raw\n");
    tap(180,258);wait_state(SAVED);assert(strstr(message,"disconnected"));
    check_wav(clip.name,16000);assert(!*pcm_path);
    strcpy(pcm_path,MIC);
    script(PCM_TOOL,"exec sleep 10\n");
    start_recording();drain_audio(last_sample+12000);
    assert(state==PROBLEM && !clip.bytes && !voice.pid);
    show(READY,"");strcpy(pcm_path,MIC);start_recording();
    assert(!record_append(&clip,(unsigned char[]){5,6},2));
    drain_audio(last_sample+5000);assert(state==SAVED);check_wav(clip.name,2);
    radio_off();assert(!radio.pid && radio.fd==-1);
}
int main(void) {
    assert(mkdtemp(card));
    storage_tests();parser_tests();
    lv_init();
    lv_disp_draw_buf_t buf;lv_disp_draw_buf_init(&buf,pixels,NULL,360*360);
    lv_disp_drv_t d;lv_disp_drv_init(&d);
    d.draw_buf=&buf;d.hor_res=d.ver_res=360;d.flush_cb=flush;d.full_refresh=1;
    lv_disp_t *screen=lv_disp_drv_register(&d);assert(screen);
    lv_indev_drv_t in;lv_indev_drv_init(&in);
    in.type=LV_INDEV_TYPE_POINTER;in.read_cb=simulate;
    lv_indev_t *input=lv_indev_drv_register(&in);assert(input);
    gui_tests();
    lv_indev_delete(input);lv_disp_remove(screen);lv_mem_free(d.draw_ctx);
    puts("Recorder: simulated touch, microphone selection, PCM, WAV and failure tests passed");
    return 0;
}
bool lv_freetype_init(uint16_t a,uint16_t b,uint32_t c) { (void)a; (void)b; (void)c; return true; }
