#include "lvgl/lvgl.h"
#include "fbdev.h"
#include "evdev.h"
#include "diagnostics.h"
#include "capture.h"
#include "bluetooth.h"
#include "usb_role.h"
#include "usb_diag.h"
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
static Bluetooth bt,rx;
static UsbRole usb_role;
static unsigned rx_revision;
static bool start_rx_pending,start_bt_pending,usb_only;
static char rx_summary[1024];
static unsigned bt_offset,bt_revision;
static bool bt_record;
static char bt_summary[768];
static TouchState touch_state;
static int touch_fd=-1;
static lv_obj_t *live_l,*live_r,*live_status,*touch_label,*touch_peak;
static enum Page {HOME,SCAN,CAPTURE_LIST,CAPTURE_ACTIVE,CAPTURE_RESULT,TOUCH,BT_MENU,BT_CHOICE,RX_MENU,AUDIO_CHOICE,USB_MENU,USB_CONFIRM} page=HOME;
enum Action {GO_SCAN=1,GO_AUDIO,GO_TOUCH,BACK,RESCAN,SAVE,PREV,NEXT,LISTEN,RECORD,STOP,RESET_TOUCH,GO_BT,BT_SCAN,BT_CANCEL,BT_DISCONNECT,BT_PREV,BT_NEXT,BT_ROW_0,BT_ROW_1,BT_LISTEN,BT_RECORD,GO_MIC,GO_RX,RX_RETRY,RX_LISTEN,RX_RECORD,GO_ALSA,GO_USB,USB_HOST,USB_ENABLE,USB_RESTORE,USB_CAPTURE,USB_RESCAN,USB_SAVE};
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
static unsigned capture_count(void){return usb_only?scan.usb_captures:scan.captures;}
static CaptureDevice *selected_device(void){
    unsigned n=selected;
    for(unsigned i=0;i<scan.captures;i++)if(!usb_only||scan.devices[i].usb){if(!n)return &scan.devices[i];--n;}
    return NULL;
}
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
    if(rx_summary[0])report_add(&report,"\n%s",rx_summary);
    if(rx.receiver)report_add(&report,"\nBluetooth receiver status: %s\nSender: %s (%s)\nPCM: %s\nCodec: %s; %u Hz; stereo; %s\n",
        rx.status,rx.sender[0]?rx.sender:"none",rx.connected[0]?rx.connected:"not connected",
        rx.pcm[0]?rx.pcm:"none",rx.codec[0]?rx.codec:"unknown",rx.rate,rx.format[0]?rx.format:"unknown");
    if(rx.diagnostics[0])report_add(&report,"\nReceiver service diagnostics:\n%s",rx.diagnostics);
    if(usb_role.path[0]||usb_role.message[0])usb_role_probe(&usb_role,SCAN_ROOT);
    if(usb_role.path[0]||usb_role.message[0])report_add(&report,"\nUSB host test: %s; role %s; previous role %s; temporary override %s\n",
        usb_role.message[0]?usb_role.message:"not changed",usb_role.role,usb_role.original[0]?usb_role.original:"not saved",usb_role.changed?"active":"no");
    if(bt.pid||bt.connected[0]||bt.profiles[0]||bt_summary[0])
        report_add(&report,"\nBluetooth: %s\nConnected address: %s\nLast selected address: %s\nAdvertised remote service UUIDs (not negotiated formats):\n%s\n",
            bt.status,bt.connected[0]?bt.connected:"none",bt.last[0]?bt.last:"none",bt.profiles[0]?bt.profiles:"not available");
    if(touch_summary[0])report_add(&report,"\n%s",touch_summary);
    if(usb_role.path[0]||usb_role.message[0]||page==USB_MENU){
        report_add(&report,"\nUDC safety check: %s; confirmed idle: %s\n",usb_role.udc_state,usb_role.unattached?"yes":"no");
        usb_diag_append(&report,SCAN_ROOT);
    }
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
    CaptureDevice *dev=selected_device();if(!dev||running)return;
    capture_init(&capture,*dev,CARD_ROOT,record);
    show(CAPTURE_ACTIVE);
    int e=pthread_create(&worker,NULL,capture_run,&capture);
    if(e){show(CAPTURE_LIST);snprintf(notice,sizeof notice,"Cannot start: %s",strerror(e));return;}
    running=true;
}
static void record_result(void)
{
    if(capture.receiver){
        snprintf(rx_summary,sizeof rx_summary,
            "Bluetooth A2DP receiver test: %s\n  Sender: %s\n  PCM: %s\n  Negotiated: %u Hz, stereo, %s, codec %s\n  Received: %u Hz, %u ch, %u bit, %u frames, L peak %u/1000, R peak %u/1000, max peak %u/1000\n  %s\n  WAV: %s\n",
            rx.connected[0]?rx.connected:"not connected",rx.sender,capture.pcm_path,
            capture.bt_rate,capture.bt_format,capture.bt_codec,
            atomic_load(&capture.rate),atomic_load(&capture.channels),atomic_load(&capture.bits),
            atomic_load(&capture.frames),atomic_load(&capture.max_l),atomic_load(&capture.max_r),atomic_load(&capture.max_peak),capture.status,
            capture.filename[0]?capture.filename:"not requested / not created");
        return;
    }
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
static void begin_bt_capture(Bluetooth *b)
{
    b->mic_ready=false;
    if(b->receiver)capture_init_rx(&capture,b->pcm,b->rate,b->format,b->codec,CARD_ROOT,bt_record);
    else capture_init_bt(&capture,b->pcm,b->rate,CARD_ROOT,bt_record);
    if(!b->rate||b->mic_error[0]){
        snprintf(capture.status,sizeof capture.status,"%s",b->mic_error[0]?b->mic_error:"No compatible Bluetooth PCM");
        record_result();show(CAPTURE_RESULT);return;
    }
    show(CAPTURE_ACTIVE);
    int e=pthread_create(&worker,NULL,capture_run_bt,&capture);
    if(e){snprintf(capture.status,sizeof capture.status,"Cannot start: %s",strerror(e));record_result();show(CAPTURE_RESULT);return;}
    running=true;
}
static void open_rx(void){
    start_bt_pending=false;bt_shutdown(&bt);
    if(rx.pid&&!rx.stopping&&rx.connected[0]){show(RX_MENU);return;}
    bt_shutdown(&rx);start_rx_pending=true;show(RX_MENU);
}
static void event(lv_event_t *e)
{
    enum Action a=(enum Action)(intptr_t)lv_event_get_user_data(e);
    switch(a){
    case GO_SCAN:scan_now();show(SCAN);break;
    case GO_AUDIO:show(AUDIO_CHOICE);break;
    case GO_ALSA:usb_only=false;scan_now();show(CAPTURE_LIST);break;
    case GO_USB:usb_role_probe(&usb_role,SCAN_ROOT);scan_now();show(USB_MENU);break;
    case USB_RESCAN:usb_role_probe(&usb_role,SCAN_ROOT);scan_now();notice[0]=0;dirty=true;break;
    case USB_SAVE:usb_role_probe(&usb_role,SCAN_ROOT);scan_now();save();break;
    case USB_HOST:show(USB_CONFIRM);break;
    case USB_ENABLE:usb_role_host(&usb_role,SCAN_ROOT);scan_now();show(USB_MENU);break;
    case USB_RESTORE:usb_role_restore(&usb_role);usb_role_probe(&usb_role,SCAN_ROOT);scan_now();dirty=true;break;
    case USB_CAPTURE:usb_only=true;scan_now();show(CAPTURE_LIST);break;
    case GO_TOUCH:touch_open();break;
    case GO_BT:show(BT_CHOICE);break;
    case GO_MIC:bt_offset=0;start_rx_pending=false;bt_shutdown(&rx);start_bt_pending=!bt.pid||bt.stopping;show(BT_MENU);break;
    case GO_RX:case RX_RETRY:open_rx();break;
    case RX_LISTEN:case RX_RECORD:bt_record=a==RX_RECORD;if(rx_check(&rx))dirty=true;break;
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
    case NEXT:if(selected+1<capture_count()){++selected;dirty=true;}break;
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
        if(page==RX_MENU){start_rx_pending=false;bt_shutdown(&rx);show(BT_CHOICE);break;}
        if(page==BT_MENU){start_bt_pending=false;show(BT_CHOICE);break;}
        if(page==CAPTURE_RESULT){show(capture.receiver?RX_MENU:capture.bluetooth?BT_MENU:CAPTURE_LIST);break;}
        if(page==CAPTURE_LIST){show(usb_only?USB_MENU:AUDIO_CHOICE);break;}
        if(page==USB_CONFIRM){show(USB_MENU);break;}
        if(page==USB_MENU){if(!usb_role_restore(&usb_role)){dirty=true;break;}show(AUDIO_CHOICE);break;}
        show(HOME);break;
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
    if(!rate)strcpy(text,capture.receiver?"Waiting for sender audio...":"Opening capture device...");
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
        button("Bluetooth tests",0,47,260,48,GO_BT,PANEL);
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
    case AUDIO_CHOICE:
        label("Audio capture",0,-86,252,MINT,false);
        button("ALSA inputs",0,-12,250,58,GO_ALSA,MINT);
        button("USB mic test",0,59,250,58,GO_USB,PANEL);
        break;
    case USB_MENU:
        label("USB microphone",0,-86,252,MINT,false);
        snprintf(text,sizeof text,"Role: %s%s\nUDC: %.20s\nUSB audio: %u / inputs: %u",
            usb_role.role,usb_role.changed?" (temporary)":"",usb_role.udc_state,scan.usb_audio,scan.usb_captures);
        label(text,0,-43,280,WHITE,true);
        if(notice[0])label(notice,0,-3,280,GOLD,true);
        else if(usb_role.changed&&(!usb_role.message[0]||strstr(usb_role.message,"Host enabled")))label("Unplug mic before restoring role",0,-3,280,GOLD,true);
        else if(usb_role.message[0])label(usb_role.message,0,-3,280,GOLD,true);
        if(usb_role.changed)button("Restore USB role",0,38,250,42,USB_RESTORE,PANEL);
        else if(strcmp(usb_role.role,"host")&&usb_role.writable)button("Try USB host mode",0,38,252,42,USB_HOST,MINT);
        else label(!strcmp(usb_role.role,"host")?"Connect USB-C microphone":"Host switch unavailable",0,38,250,GOLD,true);
        button("Rescan",-69,85,116,43,USB_RESCAN,PANEL);
        button("Save report",61,85,138,43,USB_SAVE,MINT);
        button("Test USB input",0,131,202,42,USB_CAPTURE,MINT);
        break;
    case USB_CONFIRM:
        label("Temporary USB host",0,-86,260,MINT,false);
        label("Unplug the USB cable and charger first.\nOnly connect your USB microphone after enabling host mode.\nDo not connect a PC, charger or USB storage.",0,-9,275,WHITE,true);
        button("Enable host",0,90,220,51,USB_ENABLE,MINT);
        break;
    case CAPTURE_LIST:
        label(usb_only?"USB capture":"Audio capture",0,-86,250,MINT,false);
        if(!capture_count()){
            label(usb_only?"No USB capture device\nConnect mic, then rescan.":"No ALSA capture device\nConnect USB audio, then rescan.",0,-20,270,WHITE,false);
            button("Rescan",0,60,236,54,RESCAN,MINT);
            button("Save report",0,116,185,42,SAVE,PANEL);
            if(notice[0])label(notice,0,151,175,GOLD,true);
            break;
        }
        { CaptureDevice *dev=selected_device();
        snprintf(text,sizeof text,"%u/%u  hw:%u,%u\n%.70s",selected+1,capture_count(),dev->card,dev->device,dev->name);
        label(text,0,-40,254,WHITE,true);
        button("<", -119,5,52,45,PREV,PANEL);
        button("Rescan",0,5,158,45,RESCAN,PANEL);
        button(">",119,5,52,45,NEXT,PANEL);
        button("Live level test",0,60,246,48,LISTEN,MINT);
        button("Record 10s",0,115,197,48,RECORD,PANEL);
        if(notice[0])label(notice,0,153,175,GOLD,true);
        break;}
    case BT_CHOICE:
        label("Bluetooth tests",0,-86,252,MINT,false);
        button("Headset microphone",0,-14,272,57,GO_MIC,PANEL);
        button("Audio receiver",0,54,252,57,GO_RX,MINT);
        label("Receive stereo audio from a sender",0,112,246,WHITE,true);
        break;
    case RX_MENU:
        label("Bluetooth receiver",0,-86,274,MINT,false);
        label(start_rx_pending?"Switching Bluetooth mode...":rx.status,0,-49,280,WHITE,true);
        if(start_rx_pending||rx.busy){
            label("If already paired, remove DISC on the computer and pair again.",0,0,268,WHITE,true);
            button("Save report",0,57,224,46,SAVE,MINT);
            button("Cancel",0,108,182,43,BACK,PANEL);
            if(notice[0])label(notice,0,149,183,GOLD,true);
        }else if(rx.connected[0]&&rx.pid){
            snprintf(text,sizeof text,"%.34s\n%s / %u Hz / stereo",rx.sender,rx.codec,rx.rate);
            label(text,0,-12,270,GOLD,true);
            button("Live level test",0,42,250,48,RX_LISTEN,MINT);
            button("Record 10s",0,96,220,48,RX_RECORD,PANEL);
        }else{
            label("Connect from sender",0,3,258,WHITE,true);
            button("Try again",0,58,220,49,RX_RETRY,MINT);
            button("Save report",0,113,198,43,SAVE,PANEL);
            if(notice[0])label(notice,0,151,183,GOLD,true);
        }
        break;
    case BT_MENU:
        label("Bluetooth mic",0,-86,252,MINT,false);
        label(start_bt_pending?"Switching Bluetooth mode...":bt.status,0,-51,270,WHITE,true);
        if(start_bt_pending)label("Please wait...",0,23,238,GOLD,false);
        else if(bt.busy){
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
        label(capture.receiver?"Play audio on the sender":"Speak or play into the input",0,65,250,WHITE,true);
        button("Stop",0,118,178,52,STOP,PANEL);
        update_meter();break;
    case CAPTURE_RESULT:
        label("Capture result",0,-86,252,MINT,false);
        snprintf(text,sizeof text,"%s\n%u Hz / %u ch / %u bit\n%u frames, peak %u/1000\n%s",
                 capture.status,atomic_load(&capture.rate),atomic_load(&capture.channels),atomic_load(&capture.bits),
                 atomic_load(&capture.frames),atomic_load(&capture.max_peak),capture.filename[0]?capture.filename:"No WAV file");
        label(text,0,-18,286,WHITE,true);
        button("Save report",0,67,236,50,SAVE,MINT);
        label(notice[0]?notice:(capture.receiver?"Back to receiver":capture.bluetooth?"Back to Bluetooth mic":"Back to capture devices"),0,125,214,GOLD,true);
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
    bt_poll(&bt);bt_poll(&rx);
    if(start_rx_pending&&!bt.pid&&!rx.pid){start_rx_pending=false;rx_start(&rx);dirty=true;}
    if(start_bt_pending&&!bt.pid&&!rx.pid){start_bt_pending=false;bt_start(&bt);dirty=true;}
    if(rx.revision!=rx_revision){rx_revision=rx.revision;if(page==RX_MENU)dirty=true;}
    if(rx.mic_ready&&page==RX_MENU&&!running)begin_bt_capture(&rx);
    if(bt.revision!=bt_revision){bt_revision=bt.revision;if(page==BT_MENU)dirty=true;}
    if(bt.mic_ready&&page==BT_MENU&&!running)begin_bt_capture(&bt);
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
    bt_init(&bt,CARD_ROOT,NULL);bt_init(&rx,CARD_ROOT,NULL);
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
    bt_close(&bt);bt_close(&rx);usb_role_restore(&usb_role);touch_close();evdev_close();fbdev_exit();
    ioctl(fb,FBIOPAN_DISPLAY,&original);close(fb);return result;
}
