#include "lvgl/lvgl.h"
#include "fbdev.h"
#include "evdev.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_SIZE 360
#define TOUCH_NAME "cst816t"

static lv_color_t pixels[SCREEN_SIZE * SCREEN_SIZE];
static bool open_touch(const char *path)
{
    if (path)
        return evdev_set_file(path);

    glob_t devices = {0};
    bool opened = false;
    if (glob("/dev/input/event*", 0, NULL, &devices) == 0) {
        for (size_t i = 0; i < devices.gl_pathc; ++i) {
            char name[64] = {0};
            int fd = open(devices.gl_pathv[i], O_RDONLY | O_CLOEXEC);
            if (fd < 0)
                continue;
            int result = ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
            close(fd);
            if (result > 0 && strcmp(name, TOUCH_NAME) == 0) {
                opened = evdev_set_file(devices.gl_pathv[i]);
                break;
            }
        }
    }
    globfree(&devices);
    return opened;
}

#include "exit_swipe.h"
static void check_exit_swipe(lv_indev_drv_t *driver, const lv_indev_data_t *data);
static void read_touch(lv_indev_drv_t *driver, lv_indev_data_t *data)
{
    data->continue_reading = evdev_read(driver, data);
    check_exit_swipe(driver,data);
}

static uint32_t monotonic_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000);
}

#include "session.h"
LV_FONT_DECLARE(hebrew_20);
static lv_font_t names;
static volatile sig_atomic_t done;
static void quit(int sig) { (void)sig; done=1; }

#define BG 0x101722
#define TILE 0x223044
#define PALE 0xf5f8fa
#define MUTED 0xabbdd0
#define MINT 0x61e7ca
#define RED 0xff665e
#define NOTE 0xffc877
#define FONT(n) (&lv_font_montserrat_##n)
#define BARS 35
static lv_obj_t *clock_text, *signal_text, *wave[BARS];
static int levels[BARS];
static uint32_t last_paint;
enum action {EXIT_APP, SCAN, CANCEL, PREV, NEXT, FIRST, SECOND, RECORD, STOP, AGAIN, HOME_PAGE,
             PLAY_BACK, STOP_BACK, TRASH, DELETE_YES, KEEP, OLD_MEMOS, CONVERT, NEXT_OLD, RECEIVE_AUDIO};

#include "swipe_deck.h"
static lv_obj_t *rec_parent,*rec_deck;
static lv_obj_t *rect(int x, int y, int w, int h, int radius, int color) {
    lv_obj_t *o=lv_obj_create(rec_parent?rec_parent:lv_scr_act());
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(o,w,h);
    lv_obj_set_pos(o,x-w/2,y-h/2);
    lv_obj_set_style_radius(o,radius,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
    lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
    return o;
}
static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                       int color, int w, int x, int y) {
    lv_obj_t *l=lv_label_create(parent);
    lv_obj_set_style_text_font(l,font,0);
    lv_obj_set_style_text_color(l,lv_color_hex(color),0);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_width(l,w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_height(l,font->line_height+2);
    lv_label_set_text(l,text);
    lv_obj_clear_flag(l,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(l,LV_ALIGN_CENTER,x,y);
    return l;
}
static lv_obj_t *text(const char *s,const lv_font_t *f,int color,int width,int y) {
    return label(rec_parent?rec_parent:lv_scr_act(),s,f,color,width,0,y-180);
}
static void press(lv_event_t *event) {
    enum action a=(enum action)(intptr_t)lv_event_get_user_data(event);
    if (redraw) return;
    switch (a) {
        case EXIT_APP: done=1; break;
        case SCAN: if(state==HOME)start_headset();else scan(); break;
        case RECEIVE_AUDIO: receive_audio(); break;
        case HOME_PAGE: case CANCEL:
            if(state==RECONNECT_DEVICE){cancel_headset_reconnect();break;}
            radio_off();
            if (state==RECONNECTING||(state==RX_CHECK&&clip.sealed)) show(SAVED,review_note);
            else { close_old(); record_release(&clip); show(HOME,""); }
            break;
        case PREV: if (page>0) {page--;redraw=true;} break;
        case NEXT: if ((page+1)*2<total) {page++;redraw=true;} break;
        case FIRST: case SECOND: if(rec_deck)page=(int)swipe_position(rec_deck);choose(2*page+(a==SECOND)); break;
        case RECORD: case AGAIN: start_recording(); break;
        case STOP: finish(NULL); break;
        case PLAY_BACK: play_memo(); break;
        case STOP_BACK: end_preview(NULL); break;
        case TRASH: show(CONFIRM_DELETE,""); break;
        case DELETE_YES: delete_memo(); break;
        case KEEP: show(SAVED,review_note); break;
        case OLD_MEMOS: case NEXT_OLD: browse_old(); break;
        case CONVERT: convert_old(); break;
    }
}
static lv_obj_t *button(enum action action,int x,int y,int w,int h,const char *name,int color) {
    lv_obj_t *o=rect(x,y,w,h,h/2,color);
    lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o,lv_color_hex(color==TILE ? 0x425775 : 0xffffff),LV_STATE_PRESSED);
    lv_obj_add_event_cb(o,press,LV_EVENT_CLICKED,(void *)(intptr_t)action);
    if (name) label(o,name,FONT(20),color==TILE?PALE:BG,w-8,0,0);
    return o;
}
static void caption(const char *s,int color) {
    lv_obj_t *l=text(s,FONT(14),color,202,43);
    lv_obj_set_style_text_letter_space(l,2,0);
}
static void bars(int y, int color, bool live) {
    static const int rhythm[]={4,9,15,24,13,38,58,28,14,8,22,40,18,12,7,5,3,3};
    for (int i=0;i<BARS;i++) {
        int h=live ? 4 : rhythm[abs(17-i)];
        wave[i]=rect(180+(i-17)*7,y,4,h,2,live ? TILE : color);
    }
}
static void mic(int y) {
    rect(180,y,89,89,45,0x193b40);
    rect(180,y+2,41,38,20,MINT);
    rect(180,y,35,35,18,0x193b40);
    rect(180,y-10,45,17,0,0x193b40);
    rect(180,y-7,23,39,12,MINT);
    rect(180,y+24,4,11,2,MINT);
    rect(180,y+29,21,3,2,MINT);
    for (int i=0;i<3;i++) rect(187,y-15+6*i,9,2,1,0x193b40);
}
static void elapsed(char *out, size_t n, unsigned seconds) {
    if (seconds<3600) snprintf(out,n,"%02u:%02u", seconds/60,seconds%60);
    else snprintf(out,n,"%u:%02u:%02u", seconds/3600,seconds/60%60,seconds%60);
}
static void live_update(uint32_t now) {
    if (now-last_paint<80) return;
    last_paint=now;
    char buf[24]; elapsed(buf,sizeof buf,clip.received/record_input_rate(&clip));
    lv_label_set_text(clock_text,buf);
    const char *status = !clip.received ? (receiver_mode?"Start audio on sender":"Opening microphone...") :
        (clip.received>record_input_rate(&clip)*2 && clip.maximum<16) ? "No signal. Check mute." : selected.name;
    if (strcmp(lv_label_get_text(signal_text),status)) lv_label_set_text(signal_text,status);
    memmove(levels,levels+1,(BARS-1)*sizeof levels[0]);
    levels[BARS-1]=clip.peak;
    clip.peak=0;
    for (int i=0;i<BARS;i++) {
        int v=levels[i], h=4;
        while (v>12) {h+=5;v/=2;}
        lv_obj_set_height(wave[i],h);
        lv_obj_set_y(wave[i],167-h/2);
        lv_obj_set_style_bg_color(wave[i],lv_color_hex(levels[i]>31000?NOTE:h>4?MINT:0x374a61),0);
    }
}

static lv_obj_t *progress;
static void progress_update(void) {
    char buf[36];
    if (state==PLAYING) {
        unsigned bytes=preview.wired?preview.sent:preview.sent/2*GROUP;
        elapsed(buf,sizeof buf,bytes/record_byte_rate(&clip));
        lv_bar_set_value(progress,clip.bytes?(int)((uint64_t)bytes*1000/clip.bytes):0,LV_ANIM_OFF);
    } else {
        unsigned part=(unsigned)((uint64_t)old.done*1000/old.count);
        snprintf(buf,sizeof buf,"%u%%",part/10);
        lv_bar_set_value(progress,part,LV_ANIM_OFF);
    }
    lv_label_set_text(clock_text,buf);
}
static void progress_screen(void) {
    bool playing=state==PLAYING;
    char duration[24], total_time[48];
    caption(playing?"PLAYING":"CONVERTING",MINT);
    clock_text=text("",FONT(48),PALE,300,111);
    progress=lv_bar_create(lv_scr_act());
    lv_obj_set_size(progress,242,9);
    lv_obj_align(progress,LV_ALIGN_CENTER,0,-12);
    lv_obj_set_style_bg_color(progress,lv_color_hex(TILE),LV_PART_MAIN);
    lv_obj_set_style_bg_color(progress,lv_color_hex(MINT),LV_PART_INDICATOR);
    lv_bar_set_range(progress,0,1000);
    elapsed(duration,sizeof duration,record_seconds(&clip));
    snprintf(total_time,sizeof total_time,"of %s",duration);
    text(playing?total_time:"Keeping the original",FONT(14),MUTED,280,198);
    text(playing?(preview.wired?"Wired output - low volume":selected.name):old.name,playing?&names:FONT(14),PALE,292,230);
    button(playing?STOP_BACK:CANCEL,180,287,170,51,playing?"Stop":"Cancel",TILE);
    progress_update();
}
static void audio_details(char *buf,size_t n,unsigned rate,unsigned bits){
    if(rate%1000==0)snprintf(buf,n,"%u kHz / %u-bit stereo",rate/1000,bits);
    else snprintf(buf,n,"%.1f kHz / %u-bit stereo",rate/1000.,bits);
}
static void devices_scroll(lv_event_t *e){
    if(state==DEVICES&&lv_event_get_target(e)==rec_deck)
        page=(int)swipe_position(rec_deck);
}
static void draw(void) {
    redraw=false;
    lv_obj_clean(lv_scr_act());rec_parent=NULL;rec_deck=NULL;
    char buf[48];
    switch (state) {
        case HOME:
            rec_deck=swipe_deck(lv_scr_act());rec_parent=swipe_panel(rec_deck,0);
            caption("RECORDER  3.0",MINT);
            text("Choose recording input",FONT(20),PALE,264,91);
            button(SCAN,180,139,264,65,"Headset mic",MINT);
            text("Voice memo",FONT(14),MUTED,250,182);
            button(RECEIVE_AUDIO,180,232,264,65,"BT audio receiver",MINT);
            text("High-quality stereo WAV",FONT(14),MUTED,260,278);
            swipe_hint(rec_parent,"Up: more / Right: exit",MUTED);
            rec_parent=swipe_panel(rec_deck,1);
            caption("MORE OPTIONS",MINT);
            button(OLD_MEMOS,180,139,242,66,"Old WAVs",TILE);
            text("Swipe right to exit",FONT(20),MUTED,240,224);
            swipe_hint(rec_parent,"Swipe down: recorder",MUTED);
            rec_parent=NULL;swipe_go(rec_deck,0);
            break;
        case RX_WAIT: case RX_CHECK: {
            caption("BT RECEIVER",MINT);
            lv_obj_t *spinner=lv_spinner_create(lv_scr_act(),1100,88);
            lv_obj_set_size(spinner,60,60);lv_obj_align(spinner,LV_ALIGN_CENTER,0,-77);
            lv_obj_set_style_arc_color(spinner,lv_color_hex(TILE),LV_PART_MAIN);
            lv_obj_set_style_arc_color(spinner,lv_color_hex(MINT),LV_PART_INDICATOR);
            text(message,FONT(20),PALE,310,170);
            if(state==RX_WAIT){
                text("Pair with DISC on phone or PC.",FONT(14),MUTED,300,206);
                text("Start audio if needed.",FONT(14),MUTED,272,228);
            }else text(selected.name,&names,MUTED,280,211);
            button(CANCEL,180,287,152,50,"Cancel",TILE);
            break;
        }
        case FINDING: case PAIRING: case RECONNECTING: case RECONNECT_DEVICE: {
            caption("BLUETOOTH",MINT);
            lv_obj_t *spinner=lv_spinner_create(lv_scr_act(),1100,88);
            lv_obj_set_size(spinner,62,62);
            lv_obj_align(spinner,LV_ALIGN_CENTER,0,-74);
            lv_obj_set_style_arc_color(spinner,lv_color_hex(TILE),LV_PART_MAIN);
            lv_obj_set_style_arc_color(spinner,lv_color_hex(MINT),LV_PART_INDICATOR);
            text(message,FONT(20),PALE,316,173);
            if (state!=FINDING) text(selected.name,&names,MUTED,288,210);
            else {
                text("Put your headset in pairing mode.",FONT(14),MUTED,300,207);
                text("Disconnect it from your phone.",FONT(14),MUTED,280,228);
            }
            button(CANCEL,180,287,152,50,"Cancel",TILE);
            break;
        }
        case DEVICES: {
            rec_deck=swipe_deck(lv_scr_act());
            int count=(total+1)/2;
            for(int p=0;p<count;++p){
                rec_parent=swipe_panel(rec_deck,(unsigned)p);
                caption("HEADSETS",MINT);
                for(int j=0;j<2;++j){
                    int i=p*2+j;if(i>=total)break;
                    headset *d=&devices[i];
                    lv_obj_t *row=button(j?SECOND:FIRST,180,110+77*j,266,69,NULL,TILE);
                    label(row,d->name,&names,PALE,232,0,-10);
                    snprintf(buf,sizeof buf,"%s   %s",d->known?"Paired":"New",d->addr);
                    label(row,buf,FONT(12),MUTED,232,0,14);
                }
                snprintf(buf,sizeof buf,"%d / %d",p+1,count);
                text(buf,FONT(14),MUTED,120,234);
                button(HOME_PAGE,117,278,105,52,"Back",TILE);
                button(SCAN,243,278,105,52,"Scan",MINT);
                if(count>1)swipe_hint(rec_parent,p==0?"Swipe up":p==count-1?"Swipe down":"Swipe up / down",MUTED);
            }
            rec_parent=NULL;swipe_go(rec_deck,(unsigned)page);
            lv_obj_add_event_cb(rec_deck,devices_scroll,LV_EVENT_SCROLL_END,NULL);
            break;
        }
        case READY:
            caption(receiver_mode?"AUDIO READY":"MIC READY",MINT);
            if(receiver_mode){
                text(LV_SYMBOL_BLUETOOTH,FONT(48),MINT,120,102);
                text(selected.name,&names,PALE,282,153);
                text(pcm_codec,FONT(14),MINT,244,180);
                audio_details(buf,sizeof buf,pcm_rate,pcm_format==PCM_S32?32:pcm_format==PCM_S16?16:24);
                text(buf,FONT(14),MUTED,286,208);
            }else{
                mic(108);
                text(selected.name,&names,PALE,282,179);
                text(*message?message:"48 kHz    /    Stereo WAV",FONT(14),MUTED,240,207);
            }
            button(RECORD,180,254,220,63,"Record",RED);
            button(HOME_PAGE,180,313,132,42,"Back",TILE);
            break;
        case RECORDING:
            caption("RECORDING",RED);
            elapsed(buf,sizeof buf,clip.received/record_input_rate(&clip));
            clock_text=text(buf,FONT(48),PALE,307,99);
            bars(167,MINT,true);
            memset(levels,0,sizeof levels);
            signal_text=text(receiver_mode?"Start audio on sender":"Opening microphone...",&names,MUTED,283,222);
            button(STOP,180,284,214,65,"Stop & save",RED);
            last_paint=monotonic_ms();
            break;
        case SAVED:
            caption("SAVED",MINT);
            elapsed(buf,sizeof buf,record_seconds(&clip));
            text(buf,FONT(40),PALE,278,85);
            text(clip.name,FONT(14),MUTED,306,129);
            audio_details(buf,sizeof buf,record_rate(&clip),record_bits(&clip));
            text(*message?message:buf,FONT(14),*message?NOTE:MINT,300,154);
            button(PLAY_BACK,110,202,132,54,record_native(&clip)?"Play wired":LV_SYMBOL_PLAY "  Play",MINT);
            button(TRASH,250,202,132,54,LV_SYMBOL_TRASH "  Delete",TILE);
            if (*pcm_path) button(AGAIN,180,258,224,50,"Record again",TILE);
            else button(receiver_mode?RECEIVE_AUDIO:SCAN,180,258,218,46,receiver_mode?"Reconnect audio":"Find headset",TILE);
            button(EXIT_APP,180,312,136,42,"Done",TILE);
            break;
        case PLAYING: case CONVERTING:
            progress_screen();
            break;
        case CONFIRM_DELETE:
            caption("DELETE MEMO",RED);
            text(LV_SYMBOL_TRASH,FONT(40),RED,88,101);
            text("Delete this recording?",FONT(20),PALE,304,152);
            text(clip.name,FONT(14),MUTED,312,184);
            text("This cannot be undone.",FONT(14),NOTE,300,211);
            button(DELETE_YES,116,265,116,50,"Delete",RED);
            button(KEEP,244,265,116,50,"Keep",TILE);
            break;
        case SEARCH_OLD: case OLDER:
            caption("OLD WAVS",MINT);
            if (old.input<0) {
                text(state==SEARCH_OLD?"Searching...":message,FONT(20),PALE,310,145);
                text("Looks for 8 kHz Recorder files",FONT(14),MUTED,296,181);
                text("in the Recordings folder.",FONT(14),MUTED,296,204);
                button(HOME_PAGE,180,267,166,52,"Back",TILE);
            } else {
                elapsed(buf,sizeof buf,old.count/(MIC_RATE*2));
                text(buf,FONT(40),PALE,283,89);
                text(old.name,FONT(14),PALE,310,137);
                text(*message?message:"Make a 48 kHz stereo copy",FONT(14),*message?NOTE:MINT,303,173);
                text("The original stays on the card.",FONT(14),MUTED,301,197);
                button(CONVERT,180,246,202,50,"Convert",MINT);
                button(HOME_PAGE,125,300,99,44,"Back",TILE);
                button(NEXT_OLD,235,300,99,44,"Next",TILE);
            }
            break;
        case COPIED:
            caption("COPY SAVED",MINT);
            text(LV_SYMBOL_OK,FONT(40),MINT,88,103);
            text(old.target,FONT(14),PALE,321,157);
            text("Saved in Recordings",FONT(14),MUTED,280,190);
            button(NEXT_OLD,180,245,200,50,"Next memo",MINT);
            button(HOME_PAGE,180,301,120,44,"Done",TILE);
            break;
        case PROBLEM:
            caption("RECORDER",NOTE);
            text(LV_SYMBOL_WARNING,FONT(40),NOTE,88,102);
            text(message,FONT(20),PALE,323,162);
            text(receiver_mode?"Check card and Bluetooth source.":"Check the card and headset.",FONT(14),MUTED,300,201);
            button(HOME_PAGE,180,254,174,50,"Start over",MINT);
            text("Swipe right to exit",FONT(14),MUTED,240,311);
            break;
    }
}
static void build_ui(void) {
    names=lv_font_montserrat_20; names.fallback=&hebrew_20;
    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(BG),0);
    lv_obj_clear_flag(lv_scr_act(), LV_OBJ_FLAG_SCROLLABLE);
    show(HOME,""); draw();
}
static void check_exit_swipe(lv_indev_drv_t *driver,const lv_indev_data_t *data){
    static ExitSwipe g;
    if(exit_swipe_feed(&g,driver,data,state!=RECORDING&&state!=CONVERTING&&state!=CONFIRM_DELETE))done=1;
}
int main(void){
    signal(SIGTERM,quit);
    signal(SIGHUP,quit);
    signal(SIGPIPE,SIG_IGN);
    signal(SIGINT,quit);
    const char *touch_path=NULL;
    int result = -1;
    struct fb_var_screeninfo original;
    int framebuffer = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (framebuffer < 0) {
        perror("open /dev/fb0");
        return -1;
    }
    if (ioctl(framebuffer, FBIOGET_VSCREENINFO, &original) < 0) {
        perror("FBIOGET_VSCREENINFO");
        close(framebuffer);
        return -1;
    }
    if (original.xres != SCREEN_SIZE || original.yres != SCREEN_SIZE ||
        original.bits_per_pixel != 32 || original.yres_virtual < 2 * SCREEN_SIZE) {
        fprintf(stderr, "Expected a 360x360 32-bit framebuffer with two pages\n");
        close(framebuffer);
        return -1;
    }
    if (!open_touch(touch_path)) {
        fprintf(stderr, "Cannot open touch device: %s\n", touch_path ? touch_path : TOUCH_NAME);
        close(framebuffer);
        return -1;
    }

    lv_init();
    fbdev_init();
    if (!fbdev_is_ready()) {
        fprintf(stderr, "Framebuffer page flipping is unavailable\n");
        goto cleanup;
    }

    lv_disp_draw_buf_t buffer;
    lv_disp_draw_buf_init(&buffer, pixels, NULL, SCREEN_SIZE * SCREEN_SIZE);
    lv_disp_drv_t display;
    lv_disp_drv_init(&display);
    display.draw_buf = &buffer;
    display.flush_cb = fbdev_flush;
    display.hor_res = SCREEN_SIZE;
    display.ver_res = SCREEN_SIZE;
    display.rotated = LV_DISP_ROT_180;
    display.sw_rotate = 1;
    if (!lv_disp_drv_register(&display))
        goto cleanup;

    lv_indev_drv_t touch;
    lv_indev_drv_init(&touch);
    touch.type = LV_INDEV_TYPE_POINTER;
    touch.read_cb = read_touch;
    if (!lv_indev_drv_register(&touch))
        goto cleanup;

    build_ui();
    uint32_t previous=monotonic_ms();
    while(!done && fbdev_is_ready()){
        uint32_t now=monotonic_ms();
        lv_tick_inc(now-previous);previous=now;
        poll_session(now);
        if(redraw) draw();
        if(state==RECORDING) live_update(now);
        if((state==PLAYING || state==CONVERTING) && now-last_paint>=80) {
            progress_update();last_paint=now;
        }
        lv_timer_handler();usleep(5000);
    }
    result=0;
cleanup:
    finish(NULL);
    stop_child(&speaker);
    record_release(&clip);
    close_old();
    radio_off();
    evdev_close();fbdev_exit();
    ioctl(framebuffer,FBIOPAN_DISPLAY,&original);
    close(framebuffer);return result;
}
