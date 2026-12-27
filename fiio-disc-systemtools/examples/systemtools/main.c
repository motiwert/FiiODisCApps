#include "lvgl/lvgl.h"
#include "fbdev.h"
#include "evdev.h"
#include "diagnostics.h"
#include "capture.h"
#include "bluetooth.h"
#include "exit_swipe.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <linux/fb.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_SIZE 360
#define INK 0x101b24
#define PANEL 0x29404c
#define MINT 0x64e7cb
#define WHITE 0xe2f1f1
#define GOLD 0xf6c76c
#ifndef CARD_ROOT
#define CARD_ROOT "/tmp/sdcard"
#endif
#ifndef SCAN_ROOT
#define SCAN_ROOT ""
#endif
static lv_color_t pixels[SCREEN_SIZE*SCREEN_SIZE];
static volatile sig_atomic_t done;
static char touch_path[PATH_MAX],notice[128],capture_summary[512],touch_summary[256];
static Scan scan;
static bool scanned,dirty=true,running;
static unsigned selected;
static pthread_t worker;
static Capture capture;
static Bluetooth bt;
static unsigned bt_offset,bt_revision;
static bool bt_record;
static char bt_summary[768];
static TouchState touch_state;
static int touch_fd=-1;
static lv_obj_t *live_l,*live_r,*live_status,*touch_label,*touch_peak;
static enum Page {HOME,SCAN,CAPTURE_LIST,CAPTURE_ACTIVE,CAPTURE_RESULT,TOUCH,BT_MENU} page=HOME;
enum Action {GO_SCAN=1,GO_AUDIO,GO_TOUCH,BACK,RESCAN,SAVE,PREV,NEXT,LISTEN,RECORD,STOP,RESET_TOUCH,GO_BT,BT_SCAN,BT_CANCEL,BT_DISCONNECT,BT_PREV,BT_NEXT,BT_ROW_0,BT_ROW_1,BT_LISTEN,BT_RECORD};
static void draw(void);
static void event(lv_event_t *e);
static void show(enum Page p){page=p;notice[0]=0;dirty=true;}
static void quit(int sig){(void)sig;done=1;}
static uint32_t monotonic_ms(void)
{
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);
}
static bool open_touch(void)
{
    glob_t g={0};bool ok=false;
    if(glob("/dev/input/event*",0,NULL,&g)==0){
        for(size_t i=0;i<g.gl_pathc;i++){
            char name[64]={0};
            int fd=open(g.gl_pathv[i],O_RDONLY|O_NONBLOCK|O_CLOEXEC);
            if(fd<0)continue;
            int r=ioctl(fd,EVIOCGNAME(sizeof name-1),name);close(fd);
            if(r>0&&!strcmp(name,"cst816t")&&strlen(g.gl_pathv[i])<sizeof touch_path){
                if(evdev_set_file(g.gl_pathv[i])){
                    strcpy(touch_path,g.gl_pathv[i]);ok=true;break;
                }
            }
        }
    }
    globfree(&g);return ok;
}
static void read_touch(lv_indev_drv_t *driver,lv_indev_data_t *data)
{
    static ExitSwipe gesture;
    data->continue_reading=evdev_read(driver,data);
    if(exit_swipe_feed(&gesture,driver,data,!running&&page!=TOUCH))done=1;
}
static lv_obj_t *label(const char *text,int x,int y,int w,unsigned color,bool small)
{
    lv_obj_t *l=lv_label_create(lv_scr_act());
    lv_obj_set_style_text_font(l,small?&lv_font_montserrat_14:&lv_font_montserrat_20,0);
    lv_obj_set_style_text_color(l,lv_color_hex(color),0);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_width(l,w);lv_label_set_long_mode(l,LV_LABEL_LONG_WRAP);
    lv_label_set_text(l,text);lv_obj_align(l,LV_ALIGN_CENTER,x,y);return l;
}
static void button(const char *text,int x,int y,int w,int h,enum Action a,unsigned color)
{
    lv_obj_t *b=lv_btn_create(lv_scr_act());
    lv_obj_set_size(b,w,h);lv_obj_align(b,LV_ALIGN_CENTER,x,y);
    lv_obj_set_style_radius(b,15,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(color),0);
    lv_obj_set_style_shadow_width(b,0,0);
    lv_obj_add_event_cb(b,event,LV_EVENT_CLICKED,(void*)(intptr_t)a);
    lv_obj_t *l=lv_label_create(b);lv_label_set_text(l,text);
    lv_obj_set_style_text_font(l,&lv_font_montserrat_20,0);
    lv_obj_set_style_text_color(l,lv_color_hex(color==MINT?INK:WHITE),0);
    lv_obj_center(l);
}
static void back(void){button("Back",0,-132,126,42,BACK,PANEL);}
static void scan_now(void)
{
    scan_system(&scan,SCAN_ROOT,touch_path);selected=0;scanned=true;
}
static void ensure_scan(void){if(!scanned)scan_now();}
static void remember_touch(void)
{
    if(touch_fd>=0)snprintf(touch_summary,sizeof touch_summary,
        "Touch test: advertised slots %u; MT coordinates %s; maximum observed simultaneous contacts %u (%u sync frames).\n",
        touch_state.slots,touch_state.mt?"yes":"no",touch_state.peak,touch_state.frames);
}
static void save(void)
{
    ensure_scan();remember_touch();
    /* Write the current snapshot and test results together, without changing
       the original scan or app/system directories. */
    Scan report=scan;
    if(capture_summary[0])report_add(&report,"\n%s",capture_summary);
    if(bt_summary[0])report_add(&report,"\n%s",bt_summary);
    if(bt.pid||bt.connected[0]||bt.profiles[0]||bt_summary[0])
        report_add(&report,"\nBluetooth: %s\nConnected address: %s\nLast selected address: %s\nAdvertised remote service UUIDs (not negotiated formats):\n%s\n",
            bt.status,bt.connected[0]?bt.connected:"none",bt.last[0]?bt.last:"none",bt.profiles[0]?bt.profiles:"not available");
    if(touch_summary[0])report_add(&report,"\n%s",touch_summary);
    char name[80];int err=save_report(&report,CARD_ROOT,name,sizeof name);
    if(err)snprintf(notice,sizeof notice,"Save failed: %.90s",strerror(err));
    else snprintf(notice,sizeof notice,"Saved %s",name);
    dirty=true;
}
static void touch_open(void)
{
    if(touch_fd>=0)close(touch_fd);
    touch_fd=open(touch_path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    bool mt=false;unsigned slots=touch_fd>=0?probe_touch(touch_fd,&mt):0;
    touch_reset(&touch_state,slots,mt);show(TOUCH);
}
static void touch_close(void)
{
    remember_touch();
    if(touch_fd>=0){close(touch_fd);touch_fd=-1;}
}
static void start_capture(bool record)
{
    if(!scan.captures||selected>=scan.captures||running)return;
    capture_init(&capture,scan.devices[selected],CARD_ROOT,record);
    show(CAPTURE_ACTIVE);
    int e=pthread_create(&worker,NULL,capture_run,&capture);
    if(e){show(CAPTURE_LIST);snprintf(notice,sizeof notice,"Cannot start: %s",strerror(e));return;}
    running=true;
}
static void record_result(void)
{
    if(capture.bluetooth){
        snprintf(bt_summary,sizeof bt_summary,
            "Bluetooth microphone test: %s\n  PCM: %s\n  Negotiated: %u Hz, mono, S16_LE\n  Received: %u Hz, %u ch, %u bit, %u frames, peak %u/1000\n  %s\n  WAV: %s\n",
            bt.connected[0]?bt.connected:"not connected",capture.pcm_path[0]?capture.pcm_path:"none",
            capture.bt_rate,atomic_load(&capture.rate),atomic_load(&capture.channels),atomic_load(&capture.bits),
            atomic_load(&capture.frames),atomic_load(&capture.max_peak),capture.status,
            capture.filename[0]?capture.filename:"not requested / not created");
        return;
    }
    snprintf(capture_summary,sizeof capture_summary,
        "Capture test: hw:%u,%u (%s)\n  %u Hz, %u ch, %u bit, %u frames, peak %u/1000, overruns %u\n  %s\n  WAV: %s\n",
        capture.device.card,capture.device.device,capture.device.name,
        atomic_load(&capture.rate),atomic_load(&capture.channels),atomic_load(&capture.bits),
        atomic_load(&capture.frames),atomic_load(&capture.max_peak),atomic_load(&capture.overruns),
        capture.status,capture.filename[0]?capture.filename:"not requested / not created");
}
static void begin_bt_capture(void)
{
    bt.mic_ready=false;
    capture_init_bt(&capture,bt.pcm,bt.rate,CARD_ROOT,bt_record);
    if(!bt.rate||bt.mic_error[0]){
        snprintf(capture.status,sizeof capture.status,"%s",bt.mic_error[0]?bt.mic_error:"No compatible headset mic");
        record_result();show(CAPTURE_RESULT);return;
    }
    show(CAPTURE_ACTIVE);
    int e=pthread_create(&worker,NULL,capture_run_bt,&capture);
    if(e){snprintf(capture.status,sizeof capture.status,"Cannot start: %s",strerror(e));record_result();show(CAPTURE_RESULT);return;}
    running=true;
}
static void event(lv_event_t *e)
{
    enum Action a=(enum Action)(intptr_t)lv_event_get_user_data(e);
    switch(a){
    case GO_SCAN:scan_now();show(SCAN);break;
    case GO_AUDIO:ensure_scan();show(CAPTURE_LIST);break;
    case GO_TOUCH:touch_open();break;
    case GO_BT:bt_offset=0;if(!bt.pid)bt_start(&bt);show(BT_MENU);break;
    case BT_SCAN:bt_offset=0;if(bt.pid)bt_scan(&bt);else bt_start(&bt);dirty=true;break;
    case BT_CANCEL:bt_cancel(&bt);dirty=true;break;
    case BT_DISCONNECT:bt_disconnect(&bt);dirty=true;break;
    case BT_PREV:if(bt_offset>=2){bt_offset-=2;dirty=true;}break;
    case BT_NEXT:if(bt_offset+2<bt.count){bt_offset+=2;dirty=true;}break;
    case BT_ROW_0:case BT_ROW_1:bt_connect(&bt,bt_offset+(a==BT_ROW_1));dirty=true;break;
    case BT_LISTEN:case BT_RECORD:bt_record=a==BT_RECORD;if(bt_mic(&bt))dirty=true;break;
    case RESCAN:scan_now();notice[0]=0;dirty=true;break;
    case SAVE:save();break;
    case PREV:if(selected){--selected;dirty=true;}break;
    case NEXT:if(selected+1<scan.captures){++selected;dirty=true;}break;
    case LISTEN:start_capture(false);break;
    case RECORD:start_capture(true);break;
    case STOP:if(running)atomic_store(&capture.cancel,true);break;
    case RESET_TOUCH:{
        unsigned slots=touch_state.slots;bool mt=touch_state.mt;
        touch_reset(&touch_state,slots,mt);
        /* Flush queued events from the old test; begin with fingers lifted. */
        struct input_event input;for(unsigned i=0;touch_fd>=0&&i<256&&read(touch_fd,&input,sizeof input)==sizeof input;i++){}
        touch_summary[0]=0;dirty=true;break;
    }
    case BACK:
        if(running){atomic_store(&capture.cancel,true);break;}
        if(page==TOUCH)touch_close();
        if(page==BT_MENU&&bt.mic_pending)break;
        show(page==CAPTURE_RESULT?(capture.bluetooth?BT_MENU:CAPTURE_LIST):HOME);break;
    }
}
static lv_obj_t *bar(int y)
{
    lv_obj_t *b=lv_bar_create(lv_scr_act());lv_obj_set_size(b,232,14);
    lv_obj_align(b,LV_ALIGN_CENTER,0,y);lv_bar_set_range(b,0,1000);
    lv_obj_set_style_bg_color(b,lv_color_hex(PANEL),LV_PART_MAIN);
    lv_obj_set_style_bg_color(b,lv_color_hex(MINT),LV_PART_INDICATOR);
    return b;
}
static void update_meter(void)
{
    if(!live_l||!live_r||!live_status)return;
    lv_bar_set_value(live_l,atomic_load(&capture.peak_l),LV_ANIM_OFF);
    lv_bar_set_value(live_r,atomic_load(&capture.peak_r),LV_ANIM_OFF);
    unsigned rate=atomic_load(&capture.rate),frames=atomic_load(&capture.frames);
    char text[160];
    if(!rate)strcpy(text,"Opening capture device...");
    else snprintf(text,sizeof text,"%u Hz / %u ch / %u bit\n%u.%us  peak %u/1000",
        rate,atomic_load(&capture.channels),atomic_load(&capture.bits),
        frames/rate,(frames%rate)*10/rate,atomic_load(&capture.max_peak));
    if(atomic_load(&capture.cancel))strcpy(text,"Stopping...");
    lv_label_set_text(live_status,text);
}
static void update_touch(void)
{
    if(!touch_label||!touch_peak)return;
    lv_label_set_text_fmt(touch_label,"Contacts: %u",touch_state.contacts);
    lv_label_set_text_fmt(touch_peak,"Maximum: %u",touch_state.peak);
}
static void draw(void)
{
    lv_obj_clean(lv_scr_act());dirty=false;
    live_l=live_r=live_status=touch_label=touch_peak=NULL;
    char text[384];const char *s;
    if(page!=HOME&&page!=CAPTURE_ACTIVE)back();
    switch(page){
    case HOME:
        label("System Tools",0,-113,240,MINT,false);
        button("System scan",0,-61,240,48,GO_SCAN,MINT);
        button("Audio capture",0,-7,260,48,GO_AUDIO,PANEL);
        button("Bluetooth mic",0,47,260,48,GO_BT,PANEL);
        button("Touch test",0,101,216,48,GO_TOUCH,PANEL);
        label("Swipe right to exit",0,144,190,WHITE,true);
        break;
    case SCAN:
        label("System scan",0,-86,236,MINT,false);
        s=scan.usb_driver?"driver present":scan.usb_module_file?"module file":scan.audio_config?"config enabled":scan.config_known?"config disabled":"unknown";
        snprintf(text,sizeof text,"USB audio: %s\nUSB devices: %u / audio: %u\nPlayback: %u / capture: %u\nMixer controls: %u",s,scan.usb_devices,scan.usb_audio,scan.playback,scan.captures,scan.mixers);
        label(text,0,-27,295,WHITE,true);
        button("Rescan",0,35,240,48,RESCAN,PANEL);
        button("Save report",0,90,218,48,SAVE,MINT);
        label(notice[0]?notice:"Report lists device details",0,140,194,GOLD,true);
        break;
    case CAPTURE_LIST:
        label("Audio capture",0,-86,250,MINT,false);
        if(!scan.captures){
            label("No ALSA capture device\nConnect USB audio, then rescan.",0,-20,270,WHITE,false);
            button("Rescan",0,60,236,54,RESCAN,MINT);
            button("Save report",0,116,185,42,SAVE,PANEL);
            if(notice[0])label(notice,0,151,175,GOLD,true);
            break;
        }
        { CaptureDevice *dev=&scan.devices[selected];
        snprintf(text,sizeof text,"%u/%u  hw:%u,%u\n%.70s",selected+1,scan.captures,dev->card,dev->device,dev->name);
        label(text,0,-40,254,WHITE,true);
        button("<", -119,5,52,45,PREV,PANEL);
        button("Rescan",0,5,158,45,RESCAN,PANEL);
        button(">",119,5,52,45,NEXT,PANEL);
        button("Live level test",0,60,246,48,LISTEN,MINT);
        button("Record 10s",0,115,197,48,RECORD,PANEL);
        if(notice[0])label(notice,0,153,175,GOLD,true);
        break;}
    case BT_MENU:
        label("Bluetooth mic",0,-86,252,MINT,false);
        label(bt.status,0,-51,270,WHITE,true);
        if(bt.busy){
            if(bt.reconnecting)button("Cancel reconnect",0,30,250,54,BT_CANCEL,PANEL);
            else label("Please wait...",0,23,238,GOLD,false);
        }else if(bt.connected[0]){
            const char *name=bt.connected;
            for(unsigned i=0;i<bt.count;i++)if(!strcmp(bt.rows[i].address,bt.connected)){name=bt.rows[i].name;break;}
            snprintf(text,sizeof text,"%.60s",name);label(text,0,-21,258,GOLD,true);
            button("Live level test",0,21,252,48,BT_LISTEN,MINT);
            button("Record 10s",0,75,226,48,BT_RECORD,PANEL);
            button("Disconnect",0,126,186,42,BT_DISCONNECT,PANEL);
        }else{
            if(bt_offset>=bt.count)bt_offset=0;
            if(bt.count){
                for(unsigned i=0;i<2&&bt_offset+i<bt.count;i++){
                    BtRow *r=&bt.rows[bt_offset+i];
                    snprintf(text,sizeof text,"%.21s%s",r->name,r->paired?" *":"");
                    button(text,0,-4+52*(int)i,254,46,i?BT_ROW_1:BT_ROW_0,PANEL);
                }
                button("<",-100,98,54,40,BT_PREV,PANEL);
                snprintf(text,sizeof text,"%u-%u / %u",bt_offset+1,bt_offset+2>bt.count?bt.count:bt_offset+2,bt.count);
                label(text,0,98,136,WHITE,true);
                button(">",100,98,54,40,BT_NEXT,PANEL);
            }else label(bt.pid?"No devices found":"Bluetooth not connected",0,25,260,GOLD,true);
            button(bt.pid?"Search again":"Connect",0,140,185,40,BT_SCAN,MINT);
        }
        break;
    case CAPTURE_ACTIVE:
        label(capture.record?"Test recording":"Live input",0,-103,242,MINT,false);
        live_status=label("Opening...",0,-53,280,WHITE,true);
        label("L", -135,-4,24,WHITE,true);live_l=bar(-4);
        label("R", -135,31,24,WHITE,true);live_r=bar(31);
        label("Speak or play into the input",0,65,250,WHITE,true);
        button("Stop",0,118,178,52,STOP,PANEL);
        update_meter();break;
    case CAPTURE_RESULT:
        label("Capture result",0,-86,252,MINT,false);
        snprintf(text,sizeof text,"%s\n%u Hz / %u ch / %u bit\n%u frames, peak %u/1000\n%s",
                 capture.status,atomic_load(&capture.rate),atomic_load(&capture.channels),atomic_load(&capture.bits),
                 atomic_load(&capture.frames),atomic_load(&capture.max_peak),capture.filename[0]?capture.filename:"No WAV file");
        label(text,0,-18,286,WHITE,true);
        button("Save report",0,67,236,50,SAVE,MINT);
        label(notice[0]?notice:(capture.bluetooth?"Back to Bluetooth mic":"Back to capture devices"),0,125,214,GOLD,true);
        break;
    case TOUCH:
        label("Touch test",0,-87,240,MINT,false);
        if(touch_fd<0)label("Raw touch access unavailable",0,-25,270,GOLD,true);
        else{
            snprintf(text,sizeof text,"Advertised slots: %u\nTouch with two fingers",touch_state.slots);
            label(text,0,-48,260,WHITE,true);
            touch_label=label("Contacts: 0",0,-5,235,MINT,false);
            touch_peak=label("Maximum: 0",0,31,235,WHITE,false);update_touch();
        }
        button("Reset",0,77,200,44,RESET_TOUCH,PANEL);
        button("Save report",0,126,182,42,SAVE,MINT);
        if(notice[0])label(notice,0,154,166,GOLD,true);
        break;
    }
}
static void poll_activity(void)
{
    bt_poll(&bt);
    if(bt.revision!=bt_revision){bt_revision=bt.revision;if(page==BT_MENU)dirty=true;}
    if(bt.mic_ready&&page==BT_MENU&&!running)begin_bt_capture();
    if(running){
        if(atomic_load(&capture.done)){
            pthread_join(worker,NULL);running=false;record_result();show(CAPTURE_RESULT);
        }else if(page==CAPTURE_ACTIVE&&!dirty)update_meter();
    }
    if(page==TOUCH&&touch_fd>=0){
        struct input_event ev;
        unsigned old=touch_state.contacts,peak=touch_state.peak;
        for(unsigned i=0;i<256&&read(touch_fd,&ev,sizeof ev)==sizeof ev;i++)touch_event(&touch_state,&ev);
        if(!dirty&&(old!=touch_state.contacts||peak!=touch_state.peak))update_touch();
    }
}
static void build_ui(void)
{
    bt_init(&bt,CARD_ROOT,NULL);
    lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(INK),0);
    lv_obj_clear_flag(lv_scr_act(),LV_OBJ_FLAG_SCROLLABLE);draw();
}
int main(void)
{
    signal(SIGTERM,quit);signal(SIGINT,quit);
    struct fb_var_screeninfo original;
    int fb=open("/dev/fb0",O_RDWR|O_CLOEXEC);if(fb<0)return 1;
    if(ioctl(fb,FBIOGET_VSCREENINFO,&original)<0||original.xres!=360||original.yres!=360||
       original.bits_per_pixel!=32||original.yres_virtual<720||!open_touch()){
        close(fb);return 1;
    }
    lv_init();fbdev_init();int result=1;
    if(!fbdev_is_ready())goto cleanup;
    lv_disp_draw_buf_t buffer;lv_disp_draw_buf_init(&buffer,pixels,NULL,SCREEN_SIZE*SCREEN_SIZE);
    lv_disp_drv_t display;lv_disp_drv_init(&display);
    display.draw_buf=&buffer;display.flush_cb=fbdev_flush;display.hor_res=display.ver_res=SCREEN_SIZE;
    display.rotated=LV_DISP_ROT_180;display.sw_rotate=1;
    if(!lv_disp_drv_register(&display))goto cleanup;
    lv_indev_drv_t touch;lv_indev_drv_init(&touch);touch.type=LV_INDEV_TYPE_POINTER;touch.read_cb=read_touch;
    if(!lv_indev_drv_register(&touch))goto cleanup;
    build_ui();uint32_t previous=monotonic_ms(),last_poll=previous;
    while(!done&&fbdev_is_ready()){
        uint32_t now=monotonic_ms();lv_tick_inc(now-previous);previous=now;
        if(now-last_poll>=80){last_poll=now;poll_activity();}
        if(dirty)draw();
        lv_timer_handler();usleep(5000);
    }
    result=0;
cleanup:
    if(running){atomic_store(&capture.cancel,true);pthread_join(worker,NULL);}
    bt_close(&bt);touch_close();evdev_close();fbdev_exit();
    ioctl(fb,FBIOPAN_DISPLAY,&original);close(fb);return result;
}
